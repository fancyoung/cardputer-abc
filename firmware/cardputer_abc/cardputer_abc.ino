/*
 * Cardputer-Adv ABC 早教游戏 v1.3.1
 *
 * 按字母键播放该字母音频;画面分两段 + 音频驱动:
 *   前 INTRO_MS(念字母名/发音): 大字母 平滑换色 + 弹跳 + 跟响度脉动
 *   之后(单词/唱段):           轮换 [字母, 图1..imgN],切换跟随音乐重音(响度峰值)
 * 控制: 字母键播放(可打断) / 空格 暂停继续 / =、- 音量(屏显音量条) / 其它键 "叮"
 * 结束后: 合影 ~8s → 慢速彩虹待机屏 + 调暗背光 → 空闲 30s 熄背光(播放中 3min);15min 无按键深睡(电源键唤醒)
 *
 * 板子: M5Stack Cardputer-Adv (ESP32-S3FN8, 8MB Flash, 无 PSRAM); PSRAM=Disabled
 * 编译/刷机 FQBN: m5stack:esp32:m5stack_cardputer:USBMode=default,UploadMode=cdc
 *   USBMode=default(TinyUSB)= U盘模式(MSC)必需;UploadMode=cdc = TinyUSB 下 1200bps-touch 复位,免按 BOOT 键
 * 音频: 从 SD 流式播放(3×8KB 内部 RAM 缓冲轮替 + Speaker.playRaw),边播边算 RMS 驱动画面
 */
#include <SPI.h>
#include <SD.h>
#include <M5Cardputer.h>
#include <cstring>
#include <cmath>
#include <vector>
#include <algorithm>
#include <Preferences.h>
#include "hershey_az.h"
#include "src/libhelix-mp3/mp3dec.h"     // 数字音频:卡根 /audio/<n>/ 直接放 mp3,helix 解码
#include <USB.h>                         // U 盘模式:把 SD 暴露给电脑当移动盘(需 USBMode=default 编译)
#include <USBMSC.h>
#include <WiFi.h>                        // NTP 墙钟:仅当 SD 有 /wifi.txt 才连网(需 huge_app 分区容纳 WiFi 库)
#include <time.h>
#include <esp_sleep.h>                   // 睡眠:light_sleep(200ms 轮询)+ deep_sleep(15min 后彻底断)

#define SD_SPI_SCK_PIN  40
#define SD_SPI_MISO_PIN 39
#define SD_SPI_MOSI_PIN 14
#define SD_SPI_CS_PIN   12
// Cap LoRa-1262(SX1262)与 SD 共用同一条 SPI 总线(SCK40/MISO39/MOSI14),只靠各自片选区分。
// 本固件不用 LoRa,从不初始化它 → 若机器插着 LoRa Cap,NSS 开机后浮空;一旦浮成低电平,
// SX1262 就被选中、跟着 SD 的时钟往 MISO 上吐数据,冲掉 SD 应答 → 间歇性"找不到 SD 卡"。
// 对策:碰 SPI 之前先把 NSS 拉高(取消选中)。没插 LoRa 时这两行也完全无害。
#define LORA_NSS_PIN    5
uint32_t sdMountHz = 0;          // 实际挂载成功的 SPI 速率(0=未挂载);低于 25M = 卡/触点 marginal,设置里"SD 卡信息"可见

static const uint32_t SEG_GAP_MS    = 350;
static const uint32_t INTRO_MS      = 6000;   // 写字 showcase 总时长
static const uint32_t SHOW_MS       = 700;    // 大写先整字出现
static const uint32_t WRITE_MS      = 2000;   // 每个字母一笔笔写出来的时长(大写、小写各一遍)
static const uint32_t ANIM_MS       = 40;     // 动画帧间隔(~25fps)
static const uint32_t IDLE_FRAME_MS = 1200;   // 待机屏换色
static const uint32_t SETTLE_MS     = 8000;   // 结束后合影停留时长
// 熄屏时长 = 「不在播放」时的空闲熄屏(默认 30s)。存 NVS 的 scroff;0=永不熄。
// 「播放中」用单独档 SCROFF_PLAY_MS(默认 3min):娃常听着不动、屏亮几分钟太耗电 → 亮 3min 后熄背光,音继续放(护眼)。
static const uint32_t SCROFF_PRESETS[] = {30000, 60000, 120000, 300000, 0};
static const int      SCROFF_N = sizeof(SCROFF_PRESETS) / sizeof(SCROFF_PRESETS[0]);
static const uint32_t SCROFF_PLAY_MS  = 180000;   // 播放时熄屏阈值(锚:最后按键),不停音
// 睡眠:三档阶梯节能。锚点都用「最后一次按键」。
//   30s/3min:见 screenOffMs / SCROFF_PLAY_MS,仅熄背光,不影响音频/CPU。
//   熄屏后 → light sleep(200ms 轮询,不播时才睡,音频/键盘/屏亮 都能瞬回);播放期间不进 light sleep。
//   最后按键 15min 后 → deep sleep(µA,近似关机)。播放中同样到点停音入深睡;唤醒 = 按电源键复位。
static const uint32_t DEEP_SLEEP_MS  = 900000;    // 最后按键 15min 后进 deep sleep
// 低电保护(拔线状态):平滑电压 < WARN → 底部持续横幅提示;缓冲 GRACE 或跌破 CRIT → 主动 deep sleep 自保,
// 防电池深度过放(2.9V 已经历过一次,保护板锁死+充不进的连锁灾难,见 docs/charging-detection-diagnosis.md)。
static const int      LOWBATT_WARN_MV  = 3450;    // ~10%:开始提示
static const int      LOWBATT_CRIT_MV  = 3250;    // ~3%:立即关机(不等缓冲)
static const uint32_t LOWBATT_GRACE_MS = 120000;  // 提示后缓冲 2min 再强制关
static const uint32_t LIGHT_SLEEP_US = 200 * 1000; // light sleep 每次 200ms,唤醒 → 检键盘 → 再睡
static const uint32_t FINALE_STEP_MS = 700;   // 合影逐格入镜:无重音时的兜底间隔(踩拍优先)
static const uint32_t FINALE_MIN_MS  = 200;   // 两格入镜最小间隔(防一串快重音连开)
static const uint32_t IMG_MIN_MS    = 650;    // 图片最小停留(防重音抖动)
static const uint32_t IMG_MAX_MS    = 1800;   // 没重音也兜底切
static const uint32_t FRAME_MS_DEFAULT = 110; // 翻页默认帧间隔(~9fps);包可在 pack.txt 第2行 fps=N 覆盖
static const int      MAX_FRAMES     = 60;    // 每段动画帧数自动探测上限(帧数随包而定,固件不写死)
static const size_t   CHUNK_SAMPLES = 4096;
static const int      NUM_BUFS      = 3;
static const int      MAX_IMAGES    = 3;
static const uint8_t  DEFAULT_VOLUME = 180;
static const uint8_t  BRIGHT_ON = 90, BRIGHT_DIM = 25;

static const uint16_t PALETTE[] = {TFT_RED,  TFT_ORANGE,  TFT_YELLOW, TFT_GREEN,
                                   TFT_CYAN, TFT_MAGENTA, TFT_PINK,   TFT_WHITE};
static const int PALETTE_N = sizeof(PALETTE) / sizeof(PALETTE[0]);

enum State : uint8_t { ST_IDLE, ST_PLAYING, ST_GAP, ST_PAUSED, ST_SETTINGS, ST_GAME };

State    state       = ST_IDLE;
State    pausedFrom  = ST_PLAYING;
String   packRoot    = "/packs/default";
String   packsBase   = "/packs";          // 内容包基址:boot 时若 APP_DIR/packs 存在则用它,否则回退 /packs(兼容老卡)
char     curLetter   = 0;
std::vector<String> segs;
size_t   segIdx      = 0;
String   segCover    = "";       // 当前音频封面图路径(<stem>.jpg),"" = 无
String   segTitle    = "";       // 当前音频标题(<stem>.txt 内容,无则文件名)
bool     segHasCover = false;
bool     playerChromeDrawn = false;   // 封面+标题已画(切歌才重画;viz 每帧只重画自己那块)

File     audioFile;
int16_t  bufs[NUM_BUFS][CHUNK_SAMPLES];
int      bufIdx      = 0;
uint32_t streamRate  = 24000;
size_t   dataRemaining = 0;

// —— mp3 流式解码(helix)——
static const int MP3_INBUF = 4096;       // mp3 原始字节滑窗
HMP3Decoder mp3dec   = nullptr;
uint8_t  mp3in[MP3_INBUF];
int      mp3avail    = 0;                // mp3in 里有效字节数
uint8_t* mp3ptr      = mp3in;            // 当前解码读指针(指向 mp3in 内)
bool     segIsMp3    = false;            // 当前 seg 是 mp3(走 helix)还是 wav(走 PCM)
bool     mp3Eof      = false;            // mp3 解码到尾
bool     fileEof     = false;            // 源文件读完
size_t   dataStart   = 0;        // data chunk 在文件里的起始字节(seek 用)
size_t   dataBytes   = 0;        // data chunk 总字节

uint8_t* dingBuf     = nullptr;
size_t   dingSize    = 0;
uint8_t* fxBuf       = nullptr;  // 功能提示音缓冲(复用)
static const size_t FXCAP = 96 * 1024;
uint32_t gapStart    = 0;
uint32_t lastFrame   = 0;
int      frameNo     = 0;
int      imgCount    = 0;
int      volume      = DEFAULT_VOLUME;

uint32_t letterStart = 0;        // 当前字母开始播放的时刻(跨段)
int      rotIdx      = 0;        // 0=字母, 1..imgCount=图片
uint32_t lastSwitch  = 0;
uint32_t idleSince   = 0;
int      finaleStep  = 0;        // 合影已入镜的项数(0=未开始)
bool     finaleMode  = false;    // 是否进入合影(cue=9 触发,或音频结束)
uint32_t finaleAnchor = 0;       // 合影开始时刻(入镜动画基准)
uint32_t finaleLastReveal = 0;   // 上一格入镜的时刻(踩拍/兜底节流用)
uint32_t volOverlayUntil = 0;
uint8_t  curBright   = BRIGHT_ON;
uint32_t lastInteract = 0;       // 最近一次按键/进待机的时刻(熄屏倒计时基准)
uint32_t screenOffMs = 30000;    // 「不在播放」时的空闲熄屏时长(NVS scroff,设置里可调;0=永不熄)
Preferences prefs;
bool     animFx      = true;     // 图片/字母动效开关(设置里 M 切,存 NVS);关=静态不跳不脉动
char     imgStyle    = 'A';      // 画风(设置里 S 切,存 NVS):'A'=像素 / 'B'=flat;图片在 <字母>/<style>/ 下
enum { PM_FULL = 0, PM_STEP = 1, PM_GAME = 2 };   // 模式:完整(一次播完)/逐个(同键逐段循环)/游戏(待开发,占枚举位暂不进切换)
uint8_t  playMode    = PM_FULL;  // 当前模式(设置里切,存 NVS "playmode"):完整=顺序播完该字母全部段;逐个=按字母只播1段、同键再按下一段环绕、换键归位(简单信息版);游戏=未实现
bool     cycleHold   = false;    // 单步模式:某段播完后停在当前字母候命(屏幕保留大字母闪动,不进歌曲合影,不清 curLetter 以便同键续播)
// ---- 游戏模式(P1:L1 单字母匹配;皮=打地鼠/打枪/开车,◀▶ 现场切;难度轴后续叠)----
// 核心循环:出题(大字母+念名)→ 等按 → 对=祝贺音+庆祝;错=念错键名+左右提示(零惩罚)→ 久未按重念。全程埋点。
enum GameSub : uint8_t { GS_WAIT, GS_REWARD };
enum GameTheme : uint8_t { GT_MOLE, GT_GUN, GT_DRIVE, GT_COUNT };
uint8_t  gameTheme   = GT_MOLE;  // 呈现皮(存 NVS "gtheme")
char     gameTarget  = 0;        // 当前目标字母
char     gameWrong   = 0;        // 最近按错的键(画方向提示用,0=无)
char     gamePendingSay = 0;     // 待播:错误提示音放完后再念这个键名(0=无),把"错"变顺带认字
uint8_t  gameSub     = GS_WAIT;  // 子状态:等按 / 庆祝中
uint16_t gameStreak  = 0;        // 连对数(一次过=本题零错才 +1;任何一次按错清零)
uint16_t gameCorrect = 0;        // 本局累计答对题数(不论中途错几次,答对就 +1)
uint16_t gameWrongTotal = 0;     // 本局累计按错次数
uint32_t gameRepromptAt = 0;     // 下次重念目标的时刻(久未按对的脚手架)
uint32_t gameHintUntil  = 0;     // 方向提示显示到期
uint32_t gameTimer      = 0;     // 庆祝结束 → 下一题的时刻
uint8_t  gameReprompts  = 0;     // 本题已自动重念次数(上限 GAME_REPROMPT_MAX,防无人时无限报字母)
uint8_t  gameWrongCount = 0;     // 本题累计按错次数(隐字母档:够 GAME_REVEAL_MISSES 次才亮字母;新题清零)
static const uint32_t GAME_REPROMPT_MS  = 4000;  // 首次重念等 4s(别太久)
static const uint8_t  GAME_REPROMPT_MAX = 1;     // 只自动重念 1 次,再没反应就安静(交给熄屏/深睡)
static const uint8_t  GAME_REVEAL_MISSES = 2;    // 隐字母档:按错到这么多次才亮出目标字母(把提示绑在"努力"上,不奖励被动等待);调这一个数即可
// 字母在键盘上的横向列(0=最左 9=最右),给"在你左边/右边"的方向提示;QWERTY 物理布局近似
static const uint8_t GAME_KEYCOL[26] = {0,4,2,2,2,3,4,5,7,6,7,8,6,5,8,9,0,3,1,4,6,3,1,1,5,0};
// ---- 出题配方(轴一):给什么提示。表驱动,加一行=加一个出题模式。详见 docs/game-modes-v2-design.md ----
enum GAud : uint8_t { GA_NAME, GA_WORD };            // 出题念什么:字母名 / 单词
struct PromptRecipe { bool showLetter; bool showImg; GAud aud; const char *en, *zh; };
static const PromptRecipe GPROMPTS[] = {
  { true,  false, GA_NAME, "See+Hear",   "看字母听音" },   // GP0=现状(默认)
  { false, false, GA_NAME, "Hear only",  "只听字母音" },   // GP1 去视觉拐杖
  { true,  true,  GA_NAME, "Letter+Pic", "字母音+配图" },  // GP2 过渡档(需图)
  { false, true,  GA_WORD, "Word+Pic",   "单词音+配图" },  // GP3 念词+配图找首字母(需图+词音)
  { false, false, GA_WORD, "Word only",  "只听单词音" },   // GP4 最难:纯听词找首字母
};
static const uint8_t GP_COUNT = sizeof(GPROMPTS) / sizeof(GPROMPTS[0]);
// 每字母哪些词号(1..3)真正以该字母开头 → 词→首字母游戏(GA_WORD)只从这些里选。位0=word1 位1=word2 位2=word3。
// 源=tools/fetch_images.py 的 WORDS(改词表要同步这张表);仅 X 例外:word1="box" 是 X 音不是首字母,故 0b110。
static const uint8_t GWORD_OK[26] = {
  7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,6,7,7   // A..W=7, X=6, Y,Z=7
};
uint8_t  gamePrompt_ = 0;         // 当前出题配方(存 NVS "gprompt")
uint8_t  gameWordIdx = 0;         // 词模式选中的词号 1..3(0=念字母名);埋点用
bool     gameReveal  = false;     // 本题脚手架:隐字母配方按错够 GAME_REVEAL_MISSES 次才亮出目标字母(下一题复位;被动等待不触发)
bool     gCanWord    = false;     // 能力探测:当前包有单词音原子(30-word1.wav)吗
bool     gImgAvail   = false;     // 能力探测:有无单词图能力(gImgPack 非空)
String   gImgPack    = "";        // 供图的包 slug(优先当前包,否则跨包借 us-kid);音频不跨包、图可跨包
String   gameImg     = "";        // 本题解析出的单词图路径(""=不显图),音图同源(与念的词同一词号)
// 注:gPromptOk() 等游戏函数定义放在下方游戏区(FaceExpr 枚举之后),避免 Arduino 自动原型插到类型定义之前(见 setBright 前注释)
// ---- 使用数据记录 + WiFi 预置:本应用 SD 数据统一收进 APP_DIR(不污染卡根,跟别的固件分得清)----
// 注:/packs /audio 是已有的用户内容,暂不动(挪了破坏现有卡);只把本次新增的日志/wifi 收进来。改名只需改这一行。
static const char* APP_DIR = "/cardputer-abc";
File     logFile;                          // 全程追加打开(APP_DIR/log.jsonl)
uint32_t bootCount   = 0;                  // 开机计数(NVS "bootn"),每条日志的 boot 字段
bool     haveWall    = false;              // 墙钟是否已 NTP 同步
static const time_t WALL_MIN = 1704067200; // 2024-01-01;早于此=未同步脏时间(≈1970),不盖 wall
bool     ntpTrying   = false;              // NTP 非阻塞状态机
bool     ntpConfigured = false;
uint32_t ntpStartMs  = 0;
static const int WIFI_MAX = 6;             // /wifi.txt 最多几个网络(SSID/密码交替成对)
String   apSsid[WIFI_MAX], apPass[WIFI_MAX];
int      apN = 0, apIdx = -1;              // 读到的网络数 / 当前正试第几个
uint32_t apTryMs = 0;                      // 当前网络起试时刻(逐个 8s 轮换)
String   tiBuf, tiSsidTmp;                 // 屏上文本输入缓冲 / 暂存 SSID
int      tiStage = 0;                      // 文本输入:0=输 SSID 1=输密码
uint8_t  vizMode     = 1;        // 数字播放可视化(设置里改 / Fn+V 快切,存 NVS):0=大数字 1=声波条 2=圆脉冲
bool     nightMode   = false;    // 夜间/护眼模式:屏全程黑只放音,Esc/Del 弹提示,Fn+Del 进设置改回(存 NVS)
uint32_t hintUntil   = 0;        // 夜间模式提示显示截止时刻(到点自动熄屏)
// 电池:ADV 是电压分压 ADC(非 fuel gauge),读数会随扬声器负载抖动 → 每 10s 采样 + EMA 平滑;
// 播放中不采样(负载偏低骗人)。UI 规则:充电 → 一直显示带百分比;拔电 <30% 才显(黄),<10% 红闪。
int      battPct       = -1;     // -1 = 尚未采样;之后 0..100
bool     battCharging  = false;
uint32_t battReadMs    = 0;
bool     lowBattWarned = false;  // 已提示过"电量低"?(回充上去再重置;提示=底部横幅,由 lowBattAt 驱动)
int      mvSmooth      = -1;     // 平滑电池电压 mV(EMA,低电保护判断用,抗负载瞬跌)
uint32_t lowBattAt     = 0;      // 首次进入低电(非充电)时刻,0=未进入;缓冲计时基准
uint8_t  uiLang      = 0;        // 界面语言:0=English 1=中文(存 NVS "lang")
int      settingsTop = 0;        // 设置菜单滚动:首个可见行索引
uint8_t  pickKind    = 0;        // 弹窗:0=无 1=内容包 2=语言 3=SD卡信息 4=开关说明弹窗
uint8_t  dlgKind     = 0;        // 开关弹窗:0=夜间 1=动效
bool     dlgVal      = false;    // 开关弹窗的待定值
int      pickSel     = 0, pickTop = 0;
std::vector<String> pickOpts;    // 当前弹窗选项
static const int SET_ROWS = 15;  // 设置项总数(末行=电量,只读)
static const int SET_VIS  = 6;   // 同屏显示行数(其余滚动)
// T()/setMenuFont() 的定义在 setBright() 之后(FaceExpr 枚举之后),避免 Arduino 自动原型插到类型定义之前
int      selRow      = 0;        // 设置菜单光标行(◀▶ 移动,Enter 改)

// 音频驱动:实时响度
float    levelSmooth = 0;        // 0..1 平滑响度(脉动用)
float    beatAvg     = 0;        // 长期均值(峰值检测基线)
bool     beatHit     = false;    // 检测到重音(被画面消费)

// cue 时间轴(与歌词对齐;align_cues.py 生成的 cues.txt)
static const int MAX_CUES = 48;
static const uint32_t CUE_LEAD = 150;   // 图比词提前出现的毫秒
static const uint32_t MIN_DWELL = 400;  // 图最短停留(防快速抖动;钉帧动作拍不受此限)
static const uint32_t MIN_EFF_HOLD = 450; // 钉帧动作帧最短保持:切到非动作帧前先停够(让"最后一口"看得见)
uint32_t cueT[MAX_CUES]; uint8_t cueImg[MAX_CUES]; uint8_t cueVar[MAX_CUES];
int8_t   cueFrm[MAX_CUES];        // 第4列=钉定的 effect 帧号(动作拍卡在 crunch 上);-1=非钉帧(motion 自动轮播)
int      cueN = 0;
int      curImg = -1;            // 当前显示:-1/0=字母, >0=图号
int      curVar = 0;             // 当前 variant:0=motion 1=effect
int      curFrm = -1;            // 当前钉帧号(-1=非钉帧)
uint32_t lastImgChange = 0;
// 翻页动画状态(预渲染帧 w<n><m|e><NN>.jpg 轮播;无帧则退回静态 img<n>.jpg)
// 帧数自动探测、速度按包配置 —— "动多少帧/多快/怎么动"全在 SD,固件只是哑播放器
int      flipWord = 0, flipVar = 0, flipFrame = 0, flipCount = 0;
uint32_t flipLast = 0;
uint32_t frameMs  = FRAME_MS_DEFAULT;  // 当前包的翻页速度(loadPackFps 从 pack.txt 读)
bool     songCardPack = false;          // intro_ms=0 + finale=hold_last:从第一拍显示歌词卡,播完保留
char     songStyle = 0;                 // 单画风包可能只有 A 或 B,不改用户存的画风
uint32_t pausedSongMs = 0;

M5Canvas canvas(&M5Cardputer.Display);
bool     haveCanvas  = false;
M5Canvas coverSprite(&M5Cardputer.Display);   // 78x78 封面(切歌解码一次,每帧 blit)
bool     haveCover   = false;
USBMSC   msc;                                  // U 盘模式:SD 暴露给电脑
bool     usbMscActive = false;

// ---- 待机表情脸(原生自绘:画在已有的 canvas 上,无额外大内存;no-PSRAM 板子友好)----
// 设计:ABC 引导屏为主画面,表情脸"间歇探头"几秒再缩回;临熄屏前露脸犯困;空闲键也能召出。
static const uint32_t FACE_FRAME_MS  = 33;     // 脸动画 ~30fps
static const uint32_t FACE_SHOW_MS   = 5000;   // 每次探头显示时长
static const uint32_t FACE_POP_GAP   = 22000;  // 两次探头间隔基准(再加随机)
static const uint32_t FACE_DROWSY_MS = 12000;  // 临熄屏前多久开始露脸犯困
static const uint16_t FACE_FG = 0x4FFF;        // 脸色(青);想切单色感/换配色,只改这两行
static const uint16_t FACE_BG = 0x0000;
enum FaceExpr : uint8_t { FX_NEUTRAL, FX_HAPPY, FX_SLEEPY, FX_SURPRISE, FX_WINK };
FaceExpr faceExpr      = FX_NEUTRAL;
uint32_t faceExprUntil = 0;     // 临时表情到期(0=常驻)
uint32_t faceShowUntil = 0;     // 探头显示到期(0=当前显示 ABC)
uint32_t faceNextPop   = 0;     // 下次探头时刻
uint32_t faceBlinkAt   = 0;     // 正在眨眼:开始时刻(0=没眨)
uint32_t faceNextBlink = 0;
float    faceGX = 0, faceGY = 0, faceGTX = 0, faceGTY = 0;  // 注视:当前/目标(-1..1)

// 设置菜单(家长用):Fn+Backspace 组合键进入(两键键盘对角,娃单手乱拍极难同按),数字键选内容包
static const int      MAX_PACKS_SHOWN  = 7;      // 一屏最多列几个包(数字键 1..N 选)
std::vector<String> packDirs;                    // /packs/ 下的子目录(包 slug)
std::vector<String> packLabels;                  // 对应显示名(读 pack.txt,无则用 slug)

// 字母走包目录;数字音频走卡根 /audio/<数字>/(直接丢 mp3,免 build_pack)
String letterDir() {
  if (curLetter >= '0' && curLetter <= '9') return "/audio/" + String(curLetter);
  return packRoot + "/" + curLetter;
}
// 图片按画风分子目录:<字母>/<A|B>/。音频(10-full.wav)/cues.txt 仍在 letterDir() 下,两风共享
String styleDir() { return letterDir() + "/" + (songStyle ? songStyle : imgStyle); }
bool isSongCard() { return songCardPack && curLetter >= 'A' && curLetter <= 'Z' && imgCount > 0; }
String baseName(const String& n) { int s = n.lastIndexOf('/'); return s >= 0 ? n.substring(s + 1) : n; }

void setBright(uint8_t b) { if (b != curBright) { curBright = b; M5Cardputer.Display.setBrightness(b); } }

// 电池:ADV 走 pmic_adc,isCharging() 在 M5Unified 里未实现(default 分支无 ADV 处理→返 unknown),
// 只能用电压启发式判断插电。三条组合:① 电压 >4050mV = 大概率插电 ② 相邻采样电压上升 >20mV = 充电中
// ③ 上升过一次后粘着 60s 免电压瞬跌误判为拔电。启动头 60s 提高采样频率到 3s,便于快速捕捉插电瞬间。
static int lastMv = -1;
static uint32_t chargeStickyUntil = 0;
static uint32_t bootMs = 0;
void pollBattery(uint32_t now) {
  if (bootMs == 0) bootMs = now;
  uint32_t interval = (now - bootMs < 60000) ? 3000 : 10000;    // 头 60s 每 3s 采一次,便于快速捕捉插电
  if (battPct >= 0 && now - battReadMs < interval) return;
  battReadMs = now;
  int raw = M5.Power.getBatteryLevel();
  int mv  = M5.Power.getBatteryVoltage();
  bool isC = (M5.Power.isCharging() == m5::Power_Class::is_charging_t::is_charging);
  if (!isC && mv > 4050) isC = true;                            // ①高压
  // ②上升(放宽阈值到 10mV;避开放音负载释放的跃升假阳性——游戏也放音,同样要排除,
  //   否则低电玩游戏会被误判"充电中"而压制低电保护 90s,恰好废掉最需要它的场景)
  if (!isC && lastMv > 0 && mv - lastMv > 10
      && state != ST_PLAYING && state != ST_GAP && state != ST_GAME
      && !M5Cardputer.Speaker.isPlaying(0)) {
    isC = true; chargeStickyUntil = now + 90000;                // 拉长粘着到 90s
  }
  if (!isC && now < chargeStickyUntil) isC = true;              // ③粘着
  lastMv = mv;
  // mvSmooth 只在"没放音"时更新:扬声器负载会压低读数,连续放歌会把 EMA 拖到低电阈值下造成误关机;
  // 放音期间冻结(用播放前的安静值判低电),停播后恢复采样,保护照常起效
  bool spkLoaded = (state == ST_PLAYING || state == ST_GAP) ||
                   M5Cardputer.Speaker.isPlaying(0) || M5Cardputer.Speaker.isPlaying(1);
  if (!spkLoaded) mvSmooth = (mvSmooth < 0) ? mv : (int)(mvSmooth * 0.8f + mv * 0.2f);
  battCharging = isC;
  if (raw >= 0 && raw <= 100) {
    battPct = (battPct < 0) ? raw : (int)(battPct * 0.7f + raw * 0.3f);
  } else if (battPct < 0 && mv > 3000 && mv < 4300) {
    battPct = (mv - 3300) * 100 / 900;                          // 兜底:线性 3.3V=0% / 4.2V=100%
    if (battPct < 0) battPct = 0; if (battPct > 100) battPct = 100;
  }
  if (!battCharging && battPct >= 0 && battPct < 10 && !lowBattWarned) {
    lowBattWarned = true;
    logWrite("\"ev\":\"lowbatt\",\"pct\":" + String(battPct));
  } else if (battPct >= 20) {
    lowBattWarned = false;
  }
  // 诊断:每次采样都落一行日志(便于事后回看真实读数)。字段:mv/raw/pct/chg/st(状态)
  logWrite("\"ev\":\"batt\",\"chg\":" + String(battCharging ? 1 : 0) +
           ",\"mv\":" + String(mv) + ",\"raw\":" + String(raw) +
           ",\"pct\":" + String(battPct) + ",\"st\":" + String((int)state));
}

// 是否该显示电量:字母教学/合影 期间藏起来避免抢戏;设置、弹窗、熄屏也不显;其余(待机脸/音乐播放器/歌曲空档)显。
bool shouldShowBattery() {
  if (curBright == 0 || state == ST_SETTINGS || pickKind != 0 || finaleMode) return false;
  bool letterPlaying = (state == ST_PLAYING || state == ST_GAP) &&
                       curLetter >= 'A' && curLetter <= 'Z';
  return !letterPlaying;
}

// 低电紧急横幅:无视 shouldShowBattery(玩字母/游戏时也要提示),盖在屏底(不遮中间大字母);菜单/熄屏不叠。
// 独立成函数:常规画面走 drawBatteryInto 自动带上;游戏画面事件驱动,由 gameDraw/gameTick 直画 Display。
void drawLowBattBanner(lgfx::LovyanGFX* g) {
  if (!(lowBattAt && curBright != 0 && state != ST_SETTINGS && pickKind == 0)) return;
  int W = g->width(), H = g->height(), bh = 22, by = H - bh;
  g->fillRect(0, by, W, bh, ((millis() / 600) & 1) ? TFT_RED : (uint16_t)0x6000);     // 慢闪红
  if (uiLang) g->setFont(&fonts::efontCN_16); else g->setFont(&fonts::Font2);
  g->setTextColor(TFT_WHITE); g->setTextDatum(middle_center);
  g->drawString(T("Low battery - charge!", "电量低,请充电"), W / 2, by + bh / 2 - 1);
  g->setTextDatum(top_left);
}

// 画进传入的 canvas(与主帧一起 pushSprite → 一次成帧,无闪烁)。
// UI 简洁化(2026-06-26):平时只画电池图标 + 填充比例,不显数字;精确 % 进设置菜单末行「电量」看。
// 颜色本身表达充电/低电状态:青=充电、白=正常、黄<30%、红闪<10%。
void drawBatteryInto(lgfx::LovyanGFX* g) {
  drawLowBattBanner(g);
  if (!shouldShowBattery() || battPct < 0) return;
  bool showLow = !battCharging && battPct < 30;
  if (!battCharging && !showLow) return;
  uint32_t now = millis();
  if (!battCharging && battPct < 10 && ((now / 500) & 1)) return;   // <10% 2Hz 红闪

  int w = g->width();
  int bw = 22, bh = 10, y = 2;
  int bx = w - 6 - bw;                                              // 右缘留 4px + 电池头 2px
  uint16_t color = battCharging ? TFT_CYAN : (battPct < 10 ? TFT_RED : (battPct < 30 ? TFT_YELLOW : TFT_WHITE));

  g->drawRect(bx, y, bw, bh, color);
  g->fillRect(bx + bw, y + 3, 2, bh - 6, color);                    // 电池头
  int fillW = (bw - 2) * battPct / 100;
  if (fillW > 0) g->fillRect(bx + 1, y + 1, fillW, bh - 2, color);

  if (battCharging) {                                               // ⚡ 手绘小闪电覆在电池体内(白色对青有对比)
    int lx = bx + bw / 2, ly = y + 1;                               // 顶点靠中偏上
    g->fillTriangle(lx + 2, ly,        lx - 3, ly + 5,  lx + 0, ly + 5,  TFT_WHITE);
    g->fillTriangle(lx + 0, ly + 4,    lx + 3, ly + 4,  lx - 2, ly + bh - 2, TFT_WHITE);
  }
}

// 界面语言帮助(放在 FaceExpr 等类型定义之后)
static inline const char* T(const char* en, const char* zh) { return uiLang ? zh : en; }
static inline void setMenuFont(lgfx::LovyanGFX* g) { if (uiLang) g->setFont(&fonts::efontCN_16); else g->setFont(&fonts::Font2); }

uint16_t hsv565(float h) {  // h:0..360
  float x = 1 - fabsf(fmodf(h / 60.0f, 2) - 1), r, g, b;
  if (h < 60)      { r = 1; g = x; b = 0; }
  else if (h < 120){ r = x; g = 1; b = 0; }
  else if (h < 180){ r = 0; g = 1; b = x; }
  else if (h < 240){ r = 0; g = x; b = 1; }
  else if (h < 300){ r = x; g = 0; b = 1; }
  else             { r = 1; g = 0; b = x; }
  return M5Cardputer.Display.color565(r * 255, g * 255, b * 255);
}

bool sdRawProbe();                                   // 前置声明(定义在下方);仅声明,不触发 Arduino 原型插序问题
// 致命错误屏。**只要 SD 已挂载,就必须提供进 U 盘模式的出路**——否则会死锁:
// 卡上没内容 → 报错死循环 → 进不了设置菜单 → 设不了 usbmsc 标志 → 拷不了文件 → 永远没内容。
// (恢复手段不能被它要恢复的那个错误挡住。2026-07-19 实际踩到:新卡没拷内容,只能拔卡。)
// 实现:不直接调 enterUsbMsc()——它会返回,导致 setup() 带着无效 packRoot 继续初始化。
// 改为设 NVS 标志后重启,走 setup() 里已验证的 MSC 分支(它在 resolvePack() 之前执行)。
void fatal(const char* msg) {
  auto& d = M5Cardputer.Display;
  setBright(BRIGHT_ON);                              // 夜间模式开机屏是黑的 → 致命错误必须强制点亮,否则用户只看到黑屏
  d.fillScreen(TFT_BLACK); d.setFont(&fonts::FreeSansBold9pt7b); d.setTextSize(1);
  d.setTextDatum(middle_center); d.setTextColor(TFT_RED, TFT_BLACK);
  bool canMsc = (sdMountHz != 0);                    // SD 挂上了才谈得上把它当 U 盘暴露给电脑
  d.drawString(msg, d.width() / 2, canMsc ? 50 : d.height() / 2);
  if (canMsc) {
    d.setTextColor(TFT_YELLOW, TFT_BLACK);
    if (uiLang) { d.setFont(&fonts::efontCN_16); d.drawString("按 Enter 进 U 盘模式拷文件", d.width() / 2, 86); }
    else { d.drawString("Press Enter: USB drive mode", d.width() / 2, 86); }
    while (true) {                                   // 等 Enter(其余键忽略);设标志重启进 U 盘模式
      M5Cardputer.update();
      if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()
          && M5Cardputer.Keyboard.keysState().enter) {
        prefs.putBool("usbmsc", true); delay(120); ESP.restart();
      }
      delay(30);
    }
  }
  // SD 没挂上 → 停在这里。**持续往串口重播诊断**:USB-CDC 端口在主机侧要约 1s 才枚举完,
  // 开机那批日志必然抓不到;这里每秒重播,主机随时接上都能读到,便于远程定位是"卡无应答"还是"卡在但初始化不过"。
  while (true) {
    Serial.printf("[FATAL] %s (sdMountHz=%lu)\n", msg, (unsigned long)sdMountHz);
    if (sdMountHz == 0) sdRawProbe();
    delay(1000);
  }
}

// 诊断:用最原始的 SPI 时序问卡一句 CMD0(GO_IDLE_STATE),判断卡在电气上是否应答。
// 挂载失败时调用,决定性区分两类病因:
//   resp=0x01 → 卡在、且总线通 → 问题在初始化/文件系统层(格式?驱动状态?)
//   resp=0xFF → 卡完全没应答   → 接触不良/卡槽/供电/卡本身
bool sdRawProbe() {
  // ① 先量 MISO 线的电气状态(不经 SPI 外设)。⚠️ 这条只能判"线路有没有被摁死",
  //    **不能**判卡在不在——SD 卡未被选中(CS 高)时 DO 本来就是高阻,浮空是正常现象。
  //    真正判卡在不在的是下面 ② 的 CMD0(CS 拉低后卡必须驱动数据线)。
  pinMode(SD_SPI_MISO_PIN, INPUT_PULLUP);   delay(2);
  int hiZ = digitalRead(SD_SPI_MISO_PIN);
  pinMode(SD_SPI_MISO_PIN, INPUT_PULLDOWN); delay(2);
  int loZ = digitalRead(SD_SPI_MISO_PIN);
  pinMode(SD_SPI_MISO_PIN, INPUT);
  Serial.printf("[SD] MISO 线路: 上拉=%d 下拉=%d → %s\n", hiZ, loZ,
                (hiZ == 1) ? "线路正常(可被拉高;无短路、无别的从设备抢总线)"
                           : "被摁在低电平(短路/总线被抢/卡异常)——这才是硬件故障");
  // ② SD.end() 会把 SPI 外设从引脚摘掉,之后 SPI.transfer 等于对空气说话(读回恒 0x00 的假信号)。
  //    所以发 CMD0 前必须重新把总线接回来,否则这条诊断不可信。
  SPI.end();
  SPI.begin(SD_SPI_SCK_PIN, SD_SPI_MISO_PIN, SD_SPI_MOSI_PIN, SD_SPI_CS_PIN);
  SPI.beginTransaction(SPISettings(400000, MSBFIRST, SPI_MODE0));   // 初始化必须低速
  pinMode(SD_SPI_CS_PIN, OUTPUT);
  digitalWrite(SD_SPI_CS_PIN, HIGH);
  for (int i = 0; i < 10; i++) SPI.transfer(0xFF);   // ≥74 个空闲时钟,让卡进入 SPI 模式
  digitalWrite(SD_SPI_CS_PIN, LOW);
  static const uint8_t cmd0[] = {0x40, 0, 0, 0, 0, 0x95};           // CMD0 + 固定 CRC
  for (uint8_t i = 0; i < 6; i++) SPI.transfer(cmd0[i]);
  uint8_t r = 0xFF;
  for (int i = 0; i < 16 && r == 0xFF; i++) r = SPI.transfer(0xFF); // 等 R1 应答
  digitalWrite(SD_SPI_CS_PIN, HIGH);
  SPI.transfer(0xFF);
  SPI.endTransaction();
  // 判读:0x01=卡正常应答(进 idle) / 0x00=CS 拉低后卡没驱动数据线(卡坏/没插到位/无卡) / 0xFF=完全无应答
  Serial.printf("[SD] raw CMD0 resp=0x%02X → %s\n", r,
                (r == 0x01) ? "卡应答正常(问题在初始化或文件系统层,查格式:必须 FAT32)"
                : (r == 0x00) ? "卡未驱动数据线(卡损坏/没插到位/卡不在)"
                              : "完全无应答(接触/供电/卡槽)");
  return r == 0x01;
}

uint8_t* loadWholeFile(const String& path, size_t* outSize) {
  File f = SD.open(path);
  if (!f || f.isDirectory()) return nullptr;
  size_t sz = f.size();
  uint8_t* buf = (uint8_t*)malloc(sz);
  if (buf) f.read(buf, sz);
  f.close(); *outSize = sz; return buf;
}

bool openWavStream(const String& path) {
  audioFile = SD.open(path);
  if (!audioFile || audioFile.isDirectory()) { if (audioFile) audioFile.close(); return false; }
  uint8_t hdr[12];
  if (audioFile.read(hdr, 12) != 12 || memcmp(hdr, "RIFF", 4) || memcmp(hdr + 8, "WAVE", 4)) {
    audioFile.close(); return false;
  }
  streamRate = 24000;
  uint8_t ch[8];
  while (audioFile.read(ch, 8) == 8) {
    uint32_t sz = ch[4] | (ch[5] << 8) | (ch[6] << 16) | ((uint32_t)ch[7] << 24);
    if (!memcmp(ch, "fmt ", 4)) {
      uint8_t fmt[16]; uint32_t want = sz < 16 ? sz : 16;
      audioFile.read(fmt, want);
      streamRate = fmt[4] | (fmt[5] << 8) | (fmt[6] << 16) | ((uint32_t)fmt[7] << 24);
      audioFile.seek(audioFile.position() + (sz - want) + (sz & 1));
    } else if (!memcmp(ch, "data", 4)) {
      dataStart = audioFile.position(); dataBytes = sz; dataRemaining = sz; return true;
    } else {
      audioFile.seek(audioFile.position() + sz + (sz & 1));
    }
  }
  audioFile.close(); return false;
}

// 打开 mp3:跳过开头 ID3v2 标签(让 helix 快速对齐第一帧),复位解码状态
bool openMp3Stream(const String& path) {
  audioFile = SD.open(path);
  if (!audioFile || audioFile.isDirectory()) { if (audioFile) audioFile.close(); return false; }
  uint8_t h[10];
  if (audioFile.read(h, 10) == 10 && !memcmp(h, "ID3", 3)) {
    uint32_t sz = ((uint32_t)(h[6] & 0x7f) << 21) | ((h[7] & 0x7f) << 14) | ((h[8] & 0x7f) << 7) | (h[9] & 0x7f);
    audioFile.seek(10 + sz);                          // 跳过整个 ID3v2 区
  } else {
    audioFile.seek(0);
  }
  mp3avail = 0; mp3ptr = mp3in; mp3Eof = false; fileEof = false;
  return true;
}

void resolvePack() {
  if (SD.exists(packsBase + "/active.txt")) {
    File f = SD.open(packsBase + "/active.txt"); String name = f.readString(); f.close(); name.trim();
    if (name.length() && SD.exists(packsBase + "/" + name)) { packRoot = packsBase + "/" + name; return; }
  }
  File d = SD.open(packsBase);
  if (d && d.isDirectory()) {
    for (File e = d.openNextFile(); e; e = d.openNextFile()) {
      String n = baseName(e.name());
      if (e.isDirectory() && n[0] != '_' && n[0] != '.') {   // 兜底也跳过 _game/_fx 等辅助目录(断电打断 applyPack 后别把 _game 当包)
        packRoot = packsBase + "/" + n; d.close(); return;
      }
    }
    d.close();
  }
  fatal(("no pack in " + packsBase).c_str());
}

// 读当前包 pack.txt 第2行可选 "fps=N"(或纯数字)→ 设翻页速度;无则用默认。包自定义,固件不写死
void loadPackFps() {                                 // 读 pack.txt:帧率 + 画风默认;NVS 覆盖优先
  frameMs = FRAME_MS_DEFAULT;
  bool noIntro = false, holdLast = false;
  char packStyle = 'B';                              // 包默认扁平;包可用 style=A 声明像素
  File f = SD.open(packRoot + "/pack.txt");
  if (f && !f.isDirectory()) {
    f.readStringUntil('\n');                         // 第1行=显示名,跳过
    while (f.available()) {
      String l = f.readStringUntil('\n'); l.trim(); if (l.length() == 0) continue;
      if (l.startsWith("name")) continue;             // name-en=/name-zh= 多语言显示名,packDisplayName 读
      if (l.startsWith("style=")) { char s = l.charAt(6); packStyle = (s == 'A' || s == 'a') ? 'A' : 'B'; }
      else if (l.startsWith("intro_ms=")) noIntro = l == "intro_ms=0";
      else if (l.startsWith("finale=")) holdLast = l == "finale=hold_last";
      else if (l.startsWith("fps=") || l.indexOf('=') < 0) {
        int fps = l.substring(l.indexOf('=') + 1).toInt();   // fps=N 或裸数字
        if (fps >= 1 && fps <= 60) frameMs = 1000 / fps;
      }
    }
  }
  if (f) f.close();
  songCardPack = noIntro && holdLast;
  uint8_t nv = prefs.getUChar("style", 0);           // 用户在设置里改过则用 NVS,否则用包默认
  imgStyle = (nv == 'A' || nv == 'B') ? (char)nv : packStyle;
}

// ---------- 画面 ----------
uint16_t letterColor() { return PALETTE[(curLetter - 'A' + PALETTE_N) % PALETTE_N]; }

// 画单个 Hershey 字形到 g(不清屏/不 push)。progress=写到哪,centerX 横向中心,scale 统一缩放
void drawGlyphInto(lgfx::LovyanGFX* g, const HGlyph& gl, float progress, int centerX, float scale, int bounce, uint16_t color) {
  if (progress <= 0 || gl.total == 0) return;
  int xmin = 127, xmax = -128;
  for (int i = 0; i < gl.total; i++) { xmin = std::min(xmin, (int)gl.pts[i].x); xmax = std::max(xmax, (int)gl.pts[i].x); }
  float cx = (xmin + xmax) / 2.0f;
  int H = g->height();
  float topm = (H - (HERSHEY_YMAX - HERSHEY_YMIN) * scale) / 2.0f + bounce + H / 16.0f;  // +H/16:静止点下移,跳动不冲顶
  auto SX = [&](float x) { return (int)((x - cx) * scale + centerX); };
  auto SY = [&](float y) { return (int)((y - HERSHEY_YMIN) * scale + topm); };
  const int LW = 5;
  float reveal = progress * gl.total;
  int ptBase = 0;
  for (int p = 0; p < gl.npoly; p++) {
    int L = gl.polylen[p];
    for (int j = 0; j < L - 1; j++) {
      int gi = ptBase + j;
      const HPoint& a = gl.pts[gi]; const HPoint& b = gl.pts[gi + 1];
      if (reveal >= gi + 1) {
        g->drawWideLine(SX(a.x), SY(a.y), SX(b.x), SY(b.y), LW, color);
      } else if (reveal > gi) {
        float f = reveal - gi;
        g->drawWideLine(SX(a.x), SY(a.y), SX(a.x + (b.x - a.x) * f), SY(a.y + (b.y - a.y) * f), LW, color);
        return;                                      // 写到笔尖即止
      }
    }
    ptBase += L;
  }
}

// 同屏画一对大小写:pu/pl = 大写/小写各自写到哪;左大右小,共用基线
void drawLettersFrame(float pu, float pl, float scaleMul, int bounce, uint16_t color) {
  lgfx::LovyanGFX* g = haveCanvas ? (lgfx::LovyanGFX*)&canvas : (lgfx::LovyanGFX*)&M5Cardputer.Display;
  g->fillScreen(TFT_BLACK);
  if (curLetter >= 'A' && curLetter <= 'Z') {
    float scale = (110.0f / (HERSHEY_YMAX - HERSHEY_YMIN)) * scaleMul;
    int W = g->width();
    drawGlyphInto(g, HERSHEY_UP[curLetter - 'A'], pu, W * 0.30f, scale, bounce, color);
    drawGlyphInto(g, HERSHEY_LO[curLetter - 'A'], pl, W * 0.70f, scale, bounce, color);
  } else if (curLetter >= '0' && curLetter <= '9') {   // 数字:hershey 无字形,用内置字体画大数字
    int W = g->width(), H = g->height();
    g->setTextDatum(middle_center);
    g->setFont(&fonts::FreeSansBold24pt7b); g->setTextSize(2);
    g->setTextColor(color, TFT_BLACK);
    char b[2] = {curLetter, 0};
    g->drawString(b, W / 2, H / 2 + bounce + H / 16);
  }
  drawBatteryInto(g);
  if (haveCanvas) canvas.pushSprite(0, 0);
}

// 字母动画帧:大写出现→写大写→写小写→两者保持(换色/弹跳/脉动)
void drawLetterAnim() {
  uint32_t t = millis(); uint32_t playMs = t - letterStart;
  uint16_t col = hsv565(fmodf(t * 0.06f, 360));
  int bounce = (int)(-fabsf(sinf(t * 0.006f)) * 9);   // 只向上 hop(静止点已下移,见 drawGlyphInto +H/16)
  float lv = levelSmooth; if (lv > 1) lv = 1;
  uint32_t e1 = SHOW_MS + WRITE_MS, e2 = SHOW_MS + 2 * WRITE_MS;
  float pu, pl, sMul = 1.0f; int bnc = 0;
  if (playMs < SHOW_MS)      { pu = 1; pl = 0; }                                   // 大写整字出现
  else if (playMs < e1)      { pu = (float)(playMs - SHOW_MS) / WRITE_MS; pl = 0; } // 写大写
  else if (playMs < e2)      { pu = 1; pl = (float)(playMs - e1) / WRITE_MS; }      // 写小写
  else                       { pu = 1; pl = 1; if (animFx) { sMul = 1.0f + lv * 0.2f; bnc = bounce; } } // 保持(动效开才跳/脉动)
  drawLettersFrame(pu, pl, sMul, bnc, col);
}

void drawLetterStatic(uint16_t col) {
  auto& d = M5Cardputer.Display;
  d.fillScreen(TFT_BLACK); d.setTextDatum(middle_center);
  d.setFont(&fonts::FreeSansBold24pt7b); d.setTextSize(2);
  d.setTextColor(col, TFT_BLACK);
  char buf[4] = {curLetter, ' ', (char)tolower(curLetter), 0};
  d.drawString(buf, d.width() / 2, d.height() / 2);
}

// ——— 轻量 FFT 频谱(256 点,给数字播放器可视化;fft256/computeSpectrum 实现在下方 feedLevel 附近)———
#define FFT_N 256
#define FFT_BANDS 16
static float fftRe[FFT_N], fftIm[FFT_N];
float bandTarget[FFT_BANDS] = {0};         // FFT 算出的目标高度(0..1)
float bandLvl[FFT_BANDS]    = {0};         // 每帧平滑后高度(viz 画用)
static const float FFT_SCALE = 60000.0f;   // 归一化分母:条整体太短/太长就调这个

// ——— 数字音频「播放器界面」:左封面方块 + 顶标题 + 右侧 viz 区 ———
// 封面+标题画一次(切歌重画),viz 只重画自己那块,互不擦除。

// 全部画进 canvas(双缓冲,无闪烁)。区域已由 drawPlayer 的 fillScreen 清过。
void updateBands() {                       // 每帧:快攻慢落,频谱平滑
  for (int b = 0; b < FFT_BANDS; b++) {
    if (bandTarget[b] > bandLvl[b]) bandLvl[b] = bandTarget[b];
    else bandLvl[b] *= 0.86f;
  }
}
uint16_t dim565(uint16_t c, int num, int den) {    // RGB565 调暗(做柔光晕)
  int r = (c >> 11) & 0x1F, g = (c >> 5) & 0x3F, b = c & 0x1F;
  return ((r * num / den) << 11) | ((g * num / den) << 5) | (b * num / den);
}
// viz: 频谱条(真 FFT 16 段,跨频段渐变色)
void vizSpectrum(lgfx::LovyanGFX* g, uint32_t now, int rx, int ry, int rw, int rh) {
  const int N = FFT_BANDS, gap = 2;
  int bw = (rw - (N - 1) * gap) / N; if (bw < 2) bw = 2;
  int x0 = rx + (rw - (N * bw + (N - 1) * gap)) / 2, baseY = ry + rh - 2;
  for (int i = 0; i < N; i++) {
    int h = (int)(2 + bandLvl[i] * (rh - 6));
    uint16_t col = hsv565(fmodf(200 + i * 200.0f / N + now * 0.03f, 360));
    g->fillRect(x0 + i * (bw + gap), baseY - h, bw, h, col);
  }
}
// viz: 环形频谱(16 段镜像成一圈、向外脉动、慢转)
void vizRadial(lgfx::LovyanGFX* g, uint32_t now, int rx, int ry, int rw, int rh) {
  int cx = rx + rw / 2, cy = ry + rh / 2;
  int r0 = (rw < rh ? rw : rh) / 2 - 20; if (r0 < 8) r0 = 8;
  const int M = FFT_BANDS * 2;
  for (int s = 0; s < M; s++) {
    int i = s < FFT_BANDS ? s : (M - 1 - s);
    float ang = (s / (float)M) * 2 * 3.14159265f + now * 0.0004f;
    float ca = cosf(ang), sa = sinf(ang);
    int len = (int)(3 + bandLvl[i] * (r0 * 0.9f));
    uint16_t col = hsv565(fmodf(s * 360.0f / M + now * 0.02f, 360));
    g->drawLine(cx + ca * r0, cy + sa * r0, cx + ca * (r0 + len), cy + sa * (r0 + len), col);
    g->drawLine(cx + ca * r0 + 1, cy + sa * r0, cx + ca * (r0 + len) + 1, cy + sa * (r0 + len), col);
  }
  if (curLetter) {
    g->setTextDatum(middle_center); g->setFont(&fonts::FreeSansBold18pt7b);
    g->setTextColor(TFT_WHITE, TFT_BLACK); char b[2] = {curLetter, 0}; g->drawString(b, cx, cy);
  }
}
// viz: 呼吸光球(随响度缩放 + 缓变色 + 柔光晕)
void vizOrb(lgfx::LovyanGFX* g, uint32_t now, int rx, int ry, int rw, int rh) {
  float lv = levelSmooth; if (lv > 1) lv = 1;
  int cx = rx + rw / 2, cy = ry + rh / 2;
  int rmax = (rw < rh ? rw : rh) / 2 - 4;
  int r = (int)(rmax * 0.38f + lv * rmax * 0.55f);
  uint16_t col = hsv565(fmodf(now * 0.025f, 360));
  for (int k = 4; k >= 1; k--) g->fillCircle(cx, cy, r + k * 3, dim565(col, 5 - k, 8));
  g->fillCircle(cx, cy, r, col);
  if (curLetter) {
    g->setTextDatum(middle_center); g->setFont(&fonts::FreeSansBold18pt7b);
    g->setTextColor(TFT_BLACK, col); char b[2] = {curLetter, 0}; g->drawString(b, cx, cy);
  }
}

// 标题(中文 efont,UTF-8 安全截断)+ 第几首,画进 g
void drawPlayerTitle(lgfx::LovyanGFX* g) {
  g->setTextDatum(top_left); g->setFont(&fonts::efontCN_16); g->setTextColor(TFT_CYAN, TFT_BLACK);
  String t = segTitle;
  while (t.length() > 0 && g->textWidth(t) > 232) {        // 整字符删(别从多字节中间切)
    int cut = t.length() - 1;
    while (cut > 0 && ((uint8_t)t[cut] & 0xC0) == 0x80) cut--;
    t.remove(cut);
  }
  g->drawString(t, 6, 4);
  if (segs.size() > 1) {
    g->setFont(&fonts::Font2); g->setTextDatum(top_right); g->setTextColor(TFT_DARKGREY, TFT_BLACK);
    g->drawString(String((int)segIdx + 1) + "/" + String((int)segs.size()), 236, 6);
  }
}

// 数字音频「播放器界面」一帧:标题 + viz,整屏画进 canvas 再 push(无闪烁)
void drawPlayer(uint32_t now) {
  lgfx::LovyanGFX* g = haveCanvas ? (lgfx::LovyanGFX*)&canvas : (lgfx::LovyanGFX*)&M5Cardputer.Display;
  g->fillScreen(TFT_BLACK);
  drawPlayerTitle(g);
  int rx, ry = 30, rw, rh = 100;
  if (segHasCover) {                                  // 左封面 78x78 + viz 占右侧
    g->drawRect(5, 27, 80, 80, TFT_DARKGREY);
    coverSprite.pushSprite(g, 6, 28);
    rx = 92; rw = 142;
  } else { rx = 6; rw = 228; }                        // 无封面:viz 占整块
  updateBands();
  if (vizMode == 1)      vizSpectrum(g, now, rx, ry, rw, rh);
  else if (vizMode == 2) vizRadial(g, now, rx, ry, rw, rh);
  else if (vizMode == 3) vizOrb(g, now, rx, ry, rw, rh);
  // vizMode == 0 = 无:不画(只剩封面 + 标题)
  drawBatteryInto(g);
  if (haveCanvas) canvas.pushSprite(0, 0);
}

// 数字音频暂停画面:标题 + 居中两根暂停竖条(不再是 "1 1")
void drawPlayerPaused() {
  lgfx::LovyanGFX* g = haveCanvas ? (lgfx::LovyanGFX*)&canvas : (lgfx::LovyanGFX*)&M5Cardputer.Display;
  g->fillScreen(TFT_BLACK);
  drawPlayerTitle(g);
  g->fillRect(104, 56, 13, 44, TFT_WHITE);            // ❚❚ 暂停符
  g->fillRect(123, 56, 13, 44, TFT_WHITE);
  drawBatteryInto(g);
  if (haveCanvas) canvas.pushSprite(0, 0);
}

// 按框等比缩放(contain)+居中:素材分辨率高于屏幕时不再被裁成左上角;≥2 倍时 TJpgDec 在 DCT 域降采样,不白解全图
bool drawJpgFit(const String& p, int x, int y, int w, int h) {
  return M5Cardputer.Display.drawJpgFile(SD, p.c_str(), x, y, w, h, 0, 0, 0.0f, 0.0f, middle_center);
}

void drawImage(int n) {
  String p = styleDir() + "/w" + String(n) + "m00.jpg";   // 静态/兜底=该词 motion 第 0 帧(休止姿)
  drawJpgFit(p, 0, 0, 240, 135);
}

// 翻页帧路径: <字母>/<style>/w<词号><m=motion|e=effect><两位帧号>.jpg
String framePath(int n, int var, int idx) {
  char b[8]; snprintf(b, sizeof(b), "w%d%c%02d", n, var ? 'e' : 'm', idx);
  return styleDir() + "/" + b + ".jpg";
}
// 数某词某 variant 实际有几帧(w<n><v>00,01,… 数到缺为止)—— 帧数随包,固件不写死
int countFrames(int n, int var) {
  int c = 0;
  while (c < MAX_FRAMES && SD.exists(framePath(n, var, c))) c++;
  return c;
}

// 切到某词某 variant 的翻页;没该 variant 帧退 motion,再没有就 flipCount=0(静态兜底)
void setFlip(int n, int var) {
  if (n == flipWord && var == flipVar) return;
  flipWord = n; flipVar = var; flipFrame = 0; flipLast = 0; flipCount = 0;
  if (n > 0) {
    flipCount = countFrames(n, var);
    if (flipCount == 0 && var) { flipVar = 0; flipCount = countFrames(n, 0); }  // 没特效帧退动作帧
  }
}

// 每帧推进:有帧按 frameMs(包可配)轮播,无帧画一次静态 jpg
void drawFlipTick(uint32_t now) {
  if (flipWord <= 0) return;
  if (!animFx) { if (flipFrame == 0) { drawImage(flipWord); flipFrame = 1; } return; }  // 关动效:只显静态图,不翻页
  if (flipCount == 0) {
    if (flipFrame == 0) { drawImage(flipWord); flipFrame = 1; }
    return;
  }
  if (now - flipLast < frameMs) return;
  flipLast = now;
  drawJpgFit(framePath(flipWord, flipVar, flipFrame), 0, 0, 240, 135);
  flipFrame = (flipFrame + 1) % flipCount;
}

// 合影逐格入镜:踩拍优先(检测到重音 beatHit 就开下一格),无重音则按 FINALE_STEP_MS 兜底。
// 字母(idx0)立即出;音频还在放(cue=9 触发)时跟鼓点开图,音频已停(结束触发)时退回定时。
void drawFinaleProgress(uint32_t now) {
  int maxItems = 1 + imgCount;
  if (finaleStep == 0) {                                  // 起步:清屏 + 字母立即入镜
    M5Cardputer.Display.fillScreen(TFT_BLACK);
    drawFinaleItem(0); finaleStep = 1; finaleLastReveal = now; beatHit = false;
    return;
  }
  if (finaleStep >= maxItems) return;                     // 全部入镜完毕
  bool onBeat   = beatHit && (now - finaleLastReveal >= FINALE_MIN_MS);
  bool fallback = (now - finaleLastReveal >= FINALE_STEP_MS);
  if (onBeat || fallback) {
    beatHit = false;                                      // 消费重音(避免被别处再用)
    drawFinaleItem(finaleStep); finaleStep++; finaleLastReveal = now;
  }
}

// 结尾合影:2×2 格,idx0=字母(左上)idx1/2/3=图(右上/左下/右下),逐个入镜
void drawFinaleItem(int idx) {
  auto& d = M5Cardputer.Display;
  const int CW = 116, CH = 65;
  static const int CX[4] = {2, 122, 2, 122};
  static const int CY[4] = {2, 2, 68, 68};
  if (idx == 0) {
    d.fillRect(CX[0], CY[0], CW, CH, TFT_BLACK);
    d.setTextDatum(middle_center);
    d.setFont(&fonts::FreeSansBold24pt7b); d.setTextSize(1.1);
    d.setTextColor(letterColor(), TFT_BLACK);
    char b[4] = {curLetter, ' ', (char)tolower(curLetter), 0};
    d.drawString(b, CX[0] + CW / 2, CY[0] + CH / 2);
  } else {
    String p = styleDir() + "/w" + String(idx) + "m00.jpg";   // 合影格=该词 motion 第 0 帧缩进格子
    drawJpgFit(p, CX[idx], CY[idx], CW, CH);
  }
}

void faceSetExpr(FaceExpr e, uint32_t holdMs) {
  faceExpr = e;
  faceExprUntil = holdMs ? millis() + holdMs : 0;
}

// 一只眼:happy=顶部月牙(⌒);否则圆角竖块,按 openRatio 压扁(眨眼/犯困)
static void drawEye(lgfx::LovyanGFX* g, int cx, int cy, int w, int h, float openRatio, bool happy) {
  if (happy) {
    int r = w / 2;
    g->fillCircle(cx, cy, r, FACE_FG);
    g->fillCircle(cx, cy + (int)(r * 0.6f), (int)(r * 1.1f), FACE_BG);  // 挖掉下半 → 留顶月牙
    return;
  }
  int eh = (int)(h * openRatio); if (eh < 4) eh = 4;
  g->fillRoundRect(cx - w / 2, cy - eh / 2, w, eh, w / 2, FACE_FG);
}

// 按当前 face 状态画一帧(月牙技法避开 arc 角度朝向的不确定性)
void drawFace(uint32_t now) {
  lgfx::LovyanGFX* g = haveCanvas ? (lgfx::LovyanGFX*)&canvas : (lgfx::LovyanGFX*)&M5Cardputer.Display;
  int W = g->width(), H = g->height();
  g->fillScreen(FACE_BG);

  bool sleepy = (faceExpr == FX_SLEEPY);
  float open = 1.0f;
  if (sleepy) open = 0.32f;                          // 困:半闭
  else if (faceBlinkAt) {
    uint32_t bp = now - faceBlinkAt;
    if (bp >= 150) faceBlinkAt = 0;
    else open = fabsf((float)bp / 75.0f - 1.0f);     // 1→0→1
  }
  int bob = (int)(sinf(now / 1400.0f * 6.2832f) * (sleepy ? 1.0f : 1.6f));  // 呼吸:整脸轻微上下
  faceGX += (faceGTX - faceGX) * 0.18f;              // 注视缓动
  faceGY += (faceGTY - faceGY) * 0.18f;

  int eyeW = (int)(W * 0.16f), eyeH = (int)(H * 0.40f);
  int gx = (int)(faceGX * W * 0.05f), gy = (int)(faceGY * H * 0.06f);
  int eyeY = (int)(H * 0.44f) + bob + gy;
  int lx = (int)(W * 0.34f) + gx, rx = (int)(W * 0.66f) + gx;

  bool happy = (faceExpr == FX_HAPPY || faceExpr == FX_WINK);
  bool winkL = (faceExpr == FX_WINK);
  drawEye(g, lx, eyeY, eyeW, eyeH, winkL ? 0.12f : open, happy && !winkL);
  drawEye(g, rx, eyeY, eyeW, eyeH, open, happy);

  int mx = W / 2, my = (int)(H * 0.74f) + bob;       // 嘴
  if (faceExpr == FX_SURPRISE) {
    g->fillCircle(mx, my, (int)(H * 0.07f), FACE_FG);          // O 形张嘴
    g->fillCircle(mx, my, (int)(H * 0.04f), FACE_BG);
  } else if (happy) {
    int r = (int)(W * 0.09f);                                  // 笑:底部月牙(‿)
    g->fillCircle(mx, my, r, FACE_FG);
    g->fillCircle(mx, my - (int)(r * 0.6f), (int)(r * 1.1f), FACE_BG);
  } else if (sleepy) {
    g->fillRoundRect(mx - (int)(W * 0.05f), my, (int)(W * 0.10f), 3, 1, FACE_FG);  // 平嘴
  } else {
    g->fillRoundRect(mx - (int)(W * 0.04f), my, (int)(W * 0.08f), 4, 2, FACE_FG);  // 中性小嘴
  }

  drawBatteryInto(g);
  if (haveCanvas) canvas.pushSprite(0, 0);
}

// 探头一次:重置表情 + 瞟一眼,显示 FACE_SHOW_MS 后由 updateDisplay 缩回 ABC
void startFacePop(uint32_t now, FaceExpr e) {
  faceExpr = e; faceExprUntil = 0;
  faceBlinkAt = 0; faceNextBlink = now + 1200;
  faceGX = faceGY = 0;
  faceGTX = (random(3) - 1) * 0.7f; faceGTY = (random(3) - 1) * 0.4f;  // 探头时瞟一眼
  faceShowUntil = now + FACE_SHOW_MS;
}

// 探头期间一拍:眨眼 + 表情到期,再画
void faceTick(uint32_t now) {
  if (faceExprUntil && now >= faceExprUntil) { faceExpr = FX_NEUTRAL; faceExprUntil = 0; }
  if (faceExpr == FX_NEUTRAL || faceExpr == FX_HAPPY) {
    if (!faceBlinkAt && now >= faceNextBlink) { faceBlinkAt = now; faceNextBlink = now + 1800 + random(2500); }
  }
  drawFace(now);
}

// ABC 引导屏(彩虹大字 + 提示)—— 待机主画面
void drawAbcIdle() {
  auto& d = M5Cardputer.Display;
  d.fillScreen(TFT_BLACK); d.setTextDatum(middle_center);
  d.setFont(&fonts::FreeSansBold24pt7b); d.setTextSize(1);
  const char* s[] = {"A", "B", "C"};
  for (int i = 0; i < 3; i++) {
    d.setTextColor(PALETTE[(frameNo + i) % PALETTE_N], TFT_BLACK);
    d.drawString(s[i], d.width() / 2 - 60 + i * 60, 50);
  }
  d.setTextColor(TFT_DARKGREY, TFT_BLACK);
  if (uiLang) { d.setFont(&fonts::efontCN_16); d.drawString("按任意键!", d.width() / 2, 110); }
  else { d.setFont(&fonts::FreeSansBold9pt7b); d.drawString("press any key!", d.width() / 2, 110); }
}

void drawIdle() {           // 一次性入口(开机/退设置/选包后):回到 ABC 引导屏
  faceShowUntil = 0; faceNextPop = 0;
  faceExpr = FX_NEUTRAL; faceExprUntil = 0; faceBlinkAt = 0;
  frameNo = 0; drawAbcIdle();
}

void drawPaused() {
  if (curLetter >= '0' && curLetter <= '9') { drawPlayerPaused(); return; }   // 数字:播放器暂停画面
  drawLetterStatic(letterColor());
  auto& d = M5Cardputer.Display;
  d.setFont(&fonts::FreeSansBold24pt7b); d.setTextSize(1);
  d.setTextDatum(top_right); d.setTextColor(TFT_WHITE, TFT_BLACK);
  d.drawString("||", d.width() - 6, 2); d.setTextDatum(middle_center);
}

void drawVolume() {
  auto& d = M5Cardputer.Display;
  d.fillScreen(TFT_BLACK); d.setTextDatum(middle_center);
  d.setTextColor(TFT_WHITE, TFT_BLACK);
  if (uiLang) d.setFont(&fonts::efontCN_16); else d.setFont(&fonts::FreeSansBold9pt7b);
  d.drawString(T("VOLUME", "音量"), d.width() / 2, 28);
  const int n = 10, bw = 16, gap = 5, h = 34;
  int on = (volume - 30) * n / (255 - 30);
  int total = n * bw + (n - 1) * gap, x0 = (d.width() - total) / 2, y = 70;
  for (int i = 0; i < n; i++)
    d.fillRect(x0 + i * (bw + gap), y, bw, h, i < on ? TFT_GREEN : 0x2104);
}

// 歌词卡的 cue 直接指定帧。倒序找当前最后一拍，播完/遮罩消失后也能补画，不必在待机反复读卡。
void drawSongCard(uint32_t playMs) {
  int word = 1, frame = -1;
  for (int i = cueN - 1; i >= 0; --i) {
    if (state != ST_IDLE && cueT[i] > playMs + CUE_LEAD) continue;
    if (cueImg[i] < 1 || cueImg[i] > imgCount) continue;
    word = cueImg[i];
    if (animFx) frame = cueFrm[i];
    break;
  }
  if (word == curImg && frame == curFrm) return;
  curImg = word; curFrm = frame;
  if (frame < 0 || !drawJpgFit(framePath(word, 1, frame), 0, 0, 240, 135)) drawImage(word);
  if (state == ST_PAUSED) {
    auto& d = M5Cardputer.Display;
    d.fillRect(219, 5, 16, 18, TFT_BLACK);
    d.fillRect(222, 8, 3, 12, TFT_WHITE); d.fillRect(229, 8, 3, 12, TFT_WHITE);
  }
}

void updateDisplay() {
  uint32_t now = millis();
  if (now < volOverlayUntil) return;
  if ((state == ST_PAUSED && !isSongCard()) || state == ST_SETTINGS) return;
  if (state == ST_GAME) return;                             // 游戏画面事件驱动(gameDraw),此处不每帧重画
  if (nightMode) {                                          // 夜间模式:屏常黑只放音;Esc/Del 提示显示完自动熄
    if (hintUntil) { if (now < hintUntil) return; hintUntil = 0; }
    setBright(0); return;
  }

  if (isSongCard()) {                                     // 包含逐个模式的 cycleHold，保持到熄屏或切歌
    uint32_t limit = (state == ST_PLAYING || state == ST_GAP) ? SCROFF_PLAY_MS : screenOffMs;
    if (limit && now - lastInteract > limit) { setBright(0); return; }
    if (volOverlayUntil) { volOverlayUntil = 0; curImg = -1; }  // 音量/提示覆盖了已画帧
    drawSongCard(state == ST_PAUSED ? pausedSongMs : now - letterStart);
    return;
  }

  if (state == ST_PLAYING || state == ST_GAP) {
    if (now - lastInteract > SCROFF_PLAY_MS) { setBright(0); return; }   // 播放中久无按键 → 熄背光(音继续放,护眼)
    if (finaleMode) { drawFinaleProgress(now); return; }   // 已进合影,锁定到结束
    uint32_t playMs = now - letterStart;
    if (curLetter >= '0' && curLetter <= '9') {      // 数字=放音频:播放器界面(标题+viz,canvas 双缓冲无闪)
      if (now - lastFrame >= ANIM_MS) { lastFrame = now; drawPlayer(now); }
      return;
    }
    if (playMs < INTRO_MS || imgCount == 0) {        // 字母:第一段或无图 → 动画字母(教学:写字 + 脉动)
      if (now - lastFrame >= ANIM_MS) { lastFrame = now; drawLetterAnim(); }
      return;
    }
    // 第二段:优先按 cue 时间轴切图(与歌词对齐);无 cue 文件则退回重音驱动
    if (cueN > 0) {
      int want = -1, wantVar = 0, wantFrm = -1;       // -1 = 显示字母
      for (int i = 0; i < cueN; i++) {
        if (cueT[i] <= playMs + CUE_LEAD) { want = cueImg[i]; wantVar = cueVar[i]; wantFrm = cueFrm[i]; } else break;
      }
      if (want >= 9) {                                // 合影 cue:唱到结尾立即进合影
        finaleMode = true; finaleAnchor = now; finaleStep = 0;
        drawFinaleProgress(now); return;
      }
      bool changed = (want != curImg || wantVar != curVar || wantFrm != curFrm);
      bool pinned  = (wantFrm >= 0);                  // 钉帧动作拍:不受 MIN_DWELL 限制(要跟上 crunch crunch)
      // 正在显示动作帧、要切到非动作帧时,先保持 MIN_EFF_HOLD(最后一口停留);切到下一动作拍则不挡
      bool holdBlock = (curFrm >= 0 && !pinned && now - lastImgChange < MIN_EFF_HOLD);
      if (changed && !holdBlock && (pinned || now - lastImgChange >= MIN_DWELL)) {
        curImg = want; curVar = wantVar; curFrm = wantFrm; lastImgChange = now;
        if (want <= 0) { flipWord = 0; }
        else if (pinned) {                            // 直接画钉定的 effect 帧并保持(不轮播,不被静态图覆盖)
          flipWord = want; flipVar = 1; flipCount = 0; flipFrame = 0;
          drawJpgFit(framePath(want, 1, curFrm), 0, 0, 240, 135);
        } else { setFlip(want, wantVar); }
      }
      if (curImg > 0 && curFrm < 0) drawFlipTick(now);  // 非钉帧才轮播(motion);钉帧已画好保持
      else if (curImg <= 0 && now - lastFrame >= ANIM_MS) { lastFrame = now; drawLetterAnim(); }
      return;
    }
    // 退路:重音驱动轮换 [字母, 图1..imgN](无 cue 文件;用 motion 翻页)
    bool due = (beatHit && now - lastSwitch >= IMG_MIN_MS) || (now - lastSwitch >= IMG_MAX_MS);
    if (due || lastSwitch == 0) {
      beatHit = false;
      rotIdx = (rotIdx + 1) % (imgCount + 1);
      lastSwitch = now;
      if (rotIdx > 0) setFlip(rotIdx, 0); else flipWord = 0;
    }
    if (rotIdx > 0) drawFlipTick(now);
    else if (now - lastFrame >= ANIM_MS) { lastFrame = now; drawLetterAnim(); }
    beatHit = false;
    return;
  }

  // ST_IDLE
  if (curLetter >= '0' && curLetter <= '9') {     // 数字播完:不进合影,回纯待机
    curLetter = 0; finaleMode = false; finaleStep = 0; frameNo = 0; lastFrame = 0;
    setBright(BRIGHT_DIM); return;
  }
  if (cycleHold) {                                  // 单步模式:某段播完候命,保留大字母闪动等同键续播,不进歌曲合影
    if (screenOffMs > 0 && now - lastInteract > screenOffMs) { setBright(0); cycleHold = false; return; }  // 久无操作熄背光
    if (now - lastFrame >= ANIM_MS) { lastFrame = now; drawLetterAnim(); }
    return;
  }
  if (curLetter) {
    if (!finaleMode) { finaleMode = true; finaleAnchor = now; finaleStep = 0; }  // 没 cue 触发就在结束时起合影
    if (now - idleSince < SETTLE_MS) {            // 合影逐个入镜并保持
      drawFinaleProgress(now);
    } else {
      curLetter = 0; finaleMode = false; finaleStep = 0; frameNo = 0; lastFrame = 0;
      setBright(BRIGHT_DIM);                          // 进纯待机调暗;熄屏倒计时已从歌曲播完起算
    }
    return;
  }
  if (screenOffMs > 0 && now - lastInteract > screenOffMs) { setBright(0); return; }  // 久无操作:熄背光(任意键唤醒);0=永不熄

  // 临熄屏前:表情脸露脸犯困("睡眠前显示")
  bool drowsy = (screenOffMs > 0) &&
                (now - lastInteract > (screenOffMs > FACE_DROWSY_MS ? screenOffMs - FACE_DROWSY_MS : screenOffMs / 2));
  if (drowsy) {
    if (now - lastFrame >= FACE_FRAME_MS) { lastFrame = now; faceExpr = FX_SLEEPY; faceExprUntil = 0; drawFace(now); }
    return;
  }
  // 表情脸"间歇探头"几秒,其余时间显示 ABC 引导屏
  if (faceShowUntil) {
    if (now >= faceShowUntil) {                       // 探头结束 → 缩回 ABC,排下次
      faceShowUntil = 0; faceNextPop = now + FACE_POP_GAP + random(12000);
      lastFrame = 0; frameNo = 0; drawAbcIdle(); return;
    }
    if (now - lastFrame >= FACE_FRAME_MS) { lastFrame = now; faceTick(now); }
    return;
  }
  if (faceNextPop == 0) faceNextPop = now + FACE_POP_GAP;
  if (now >= faceNextPop) { startFacePop(now, FX_HAPPY); lastFrame = 0; return; }  // 时间到 → 探头
  if (now - lastFrame < IDLE_FRAME_MS) return;        // ABC 引导屏:彩虹换色
  lastFrame = now; frameNo++; drawAbcIdle();
}

// ---------- 音频 ----------
// mp3 内嵌封面(ID3v2 APIC)→ 解进 coverSprite(78x78 contain)。成功返回 true
bool loadEmbeddedCover(const String& path) {
  File f = SD.open(path);
  if (!f) return false;
  uint8_t h[10];
  bool ok = false;
  if (f.read(h, 10) == 10 && !memcmp(h, "ID3", 3)) {
    int ver = h[3];
    uint32_t tagSize = ((uint32_t)(h[6] & 0x7f) << 21) | ((h[7] & 0x7f) << 14) | ((h[8] & 0x7f) << 7) | (h[9] & 0x7f);
    uint32_t pos = 0;
    while (pos + 10 < tagSize) {
      uint8_t fh[10];
      if (f.read(fh, 10) != 10 || fh[0] == 0) break;   // 读完/进入 padding
      uint32_t fsz = (ver >= 4)
        ? (((uint32_t)(fh[4] & 0x7f) << 21) | ((fh[5] & 0x7f) << 14) | ((fh[6] & 0x7f) << 7) | (fh[7] & 0x7f))   // v2.4 synchsafe
        : (((uint32_t)fh[4] << 24) | (fh[5] << 16) | (fh[6] << 8) | fh[7]);                                       // v2.3
      pos += 10 + fsz;
      if (!memcmp(fh, "APIC", 4) && fsz > 0 && fsz < 140000) {   // 封一般 <140KB,过大跳过防 OOM
        uint8_t* buf = (uint8_t*)malloc(fsz);
        if (buf && (uint32_t)f.read(buf, fsz) == fsz) {
          uint8_t enc = buf[0];
          int i = 1;
          while (i < (int)fsz && buf[i] != 0) i++; i++;           // 跳 mime\0
          i++;                                                    // 图片类型 1 字节
          if (enc == 1 || enc == 2) { while (i + 1 < (int)fsz && !(buf[i] == 0 && buf[i + 1] == 0)) i += 2; i += 2; }  // UTF-16 描述 \0\0
          else { while (i < (int)fsz && buf[i] != 0) i++; i++; }   // 单字节描述 \0
          if (i < (int)fsz) {
            coverSprite.fillScreen(TFT_BLACK);
            ok = coverSprite.drawJpg(buf + i, fsz - i, 0, 0, 78, 78, 0, 0, 0.0f, 0.0f);   // zoom=0 → contain 78x78
          }
        }
        if (buf) free(buf);
        break;                                          // APIC 找到一张即停(不论解码成败)
      }
      f.seek(f.position() + fsz);
    }
  }
  f.close();
  return ok;
}

// 目录兜底封面:<dir>/cover.jpg|folder.jpg|cover.png|folder.png → coverSprite
bool loadFolderCover(const String& dir) {
  const char* names[] = {"/cover.jpg", "/folder.jpg", "/cover.png", "/folder.png"};
  for (auto nm : names) {
    String p = dir + nm;
    if (!SD.exists(p)) continue;
    coverSprite.fillScreen(TFT_BLACK);
    bool png = p.endsWith(".png");
    bool ok = png ? coverSprite.drawPngFile(SD, p.c_str(), 0, 0, 78, 78, 0, 0, 0.0f, 0.0f)
                  : coverSprite.drawJpgFile(SD, p.c_str(), 0, 0, 78, 78, 0, 0, 0.0f, 0.0f);
    if (ok) return true;
  }
  return false;
}

// 读当前音频的封面+标题(随 segIdx 变),供播放器界面用
void loadSegMeta() {
  String name = segs[segIdx];
  int dot = name.lastIndexOf('.');
  String stem = (dot > 0) ? name.substring(0, dot) : name;
  segTitle = stem;                                    // 标题=文件名(中文已能显示)
  segHasCover = false;
  if (haveCover) {                                    // 封面:mp3 内嵌优先,否则目录 cover.jpg/folder.jpg
    if (segIsMp3 && loadEmbeddedCover(letterDir() + "/" + name)) segHasCover = true;
    else if (loadFolderCover(letterDir())) segHasCover = true;
  }
  playerChromeDrawn = false;
}

void beginSegment() {
  while (segIdx < segs.size()) {
    String fn = segs[segIdx]; String lo = fn; lo.toLowerCase();
    bool isMp3 = lo.endsWith(".mp3");
    bool ok = isMp3 ? openMp3Stream(letterDir() + "/" + fn) : openWavStream(letterDir() + "/" + fn);
    if (ok) { segIsMp3 = isMp3; bufIdx = 0; state = ST_PLAYING; loadSegMeta(); return; }
    segIdx++;
  }
  state = ST_IDLE; idleSince = millis(); finaleStep = 0;
  lastInteract = idleSince;                            // 歌曲播完起算熄屏 60s(含 8s 合影)
}

void startLetter(char c) {
  M5Cardputer.Speaker.stop(0);
  if (audioFile) audioFile.close();
  curLetter = c; segIdx = 0; frameNo = 0; lastFrame = 0; dataRemaining = 0;
  finaleStep = 0; finaleMode = false; cycleHold = false; letterStart = millis(); rotIdx = 0; lastSwitch = 0;
  levelSmooth = 0; beatAvg = 0; beatHit = false;
  segs.clear();
  File d = SD.open(letterDir());
  if (d && d.isDirectory()) {
    for (File e = d.openNextFile(); e; e = d.openNextFile()) {
      if (e.isDirectory()) continue;
      String n = baseName(e.name()); String ln = n; ln.toLowerCase();
      if (n.startsWith(".")) continue;                // 跳过 macOS 隐藏文件/资源叉(._xxx)
      if (ln.endsWith(".wav") || ln.endsWith(".mp3")) segs.push_back(n);
    }
    d.close();
  }
  std::sort(segs.begin(), segs.end());
  if ((c >= '0' && c <= '9') && segs.empty()) {     // 空数字目录:给提示,不进播放/合影黑屏
    auto& d = M5Cardputer.Display;
    d.fillScreen(TFT_BLACK); d.setTextDatum(middle_center);
    d.setFont(&fonts::FreeSansBold24pt7b); d.setTextColor(TFT_DARKGREY, TFT_BLACK);
    char b[2] = {c, 0}; d.drawString(b, 120, 50);
    d.setTextColor(TFT_DARKGREY, TFT_BLACK);
    if (uiLang) d.setFont(&fonts::efontCN_16); else d.setFont(&fonts::Font2);
    d.drawString(T("no audio here", "这里没有音频"), 120, 100);
    state = ST_IDLE; curLetter = 0; idleSince = millis(); lastInteract = idleSince;
    return;
  }
  songStyle = 0;
  if (songCardPack && c >= 'A' && c <= 'Z' && !SD.exists(styleDir() + "/w1m00.jpg"))
    songStyle = imgStyle == 'A' ? 'B' : 'A';
  imgCount = 0;   // 词数=有几个 w<n>m00(随包,与画风无关,但按当前 style 目录探测)
  for (int i = 1; i <= MAX_IMAGES; i++) {
    if (SD.exists(styleDir() + "/w" + String(i) + "m00.jpg")) imgCount = i; else break;
  }
  // 载入 cue 时间轴(每行 "time img [variant [frame]]";frame=钉定 effect 帧,卡在动作拍上)
  cueN = 0; curImg = -1; curVar = 0; curFrm = -1; lastImgChange = 0;
  flipWord = 0; flipFrame = 0; flipCount = 0;
  File cf = SD.open(letterDir() + "/cues.txt");
  if (cf) {
    while (cf.available() && cueN < MAX_CUES) {
      String line = cf.readStringUntil('\n'); line.trim();
      if (line.length() == 0) continue;
      int f[4] = {0, 0, 0, -1}, fi = 0, start = 0;   // time, img, var, frame(默认-1)
      for (int k = 0; k <= line.length() && fi < 4; k++) {
        if (k == line.length() || line[k] == ' ') {
          if (k > start) { f[fi++] = line.substring(start, k).toInt(); }
          start = k + 1;
        }
      }
      if (fi >= 2) {
        cueT[cueN] = f[0]; cueImg[cueN] = f[1]; cueVar[cueN] = f[2]; cueFrm[cueN] = (fi >= 4 ? f[3] : -1);
        cueN++;
      }
    }
    cf.close();
  }
  beginSegment();
  if (isSongCard()) letterStart = millis();          // 扫目录、读 cue 和打开音频的耗时不计入歌词
}

// 把一块 PCM 的幅度并入 viz/重音状态
void fft256() {                            // 原地 radix-2 复数 FFT(宏/全局见 viz 区前)
  for (int i = 1, j = 0; i < FFT_N; i++) {
    int bit = FFT_N >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) { float t = fftRe[i]; fftRe[i] = fftRe[j]; fftRe[j] = t; t = fftIm[i]; fftIm[i] = fftIm[j]; fftIm[j] = t; }
  }
  for (int len = 2; len <= FFT_N; len <<= 1) {
    float ang = -2.0f * 3.14159265f / len, wr = cosf(ang), wi = sinf(ang);
    for (int i = 0; i < FFT_N; i += len) {
      float cr = 1, ci = 0;
      for (int k = 0; k < len / 2; k++) {
        int a = i + k, b = a + len / 2;
        float vr = fftRe[b] * cr - fftIm[b] * ci, vi = fftRe[b] * ci + fftIm[b] * cr;
        fftRe[b] = fftRe[a] - vr; fftIm[b] = fftIm[a] - vi;
        fftRe[a] += vr;           fftIm[a] += vi;
        float ncr = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = ncr;
      }
    }
  }
}

void computeSpectrum(int16_t* p, int samples) {   // 取一窗 → Hann → FFT → 16 段 → bandTarget[]
  if (samples < FFT_N) return;
  for (int i = 0; i < FFT_N; i++) {
    float w = 0.5f - 0.5f * cosf(2.0f * 3.14159265f * i / (FFT_N - 1));
    fftRe[i] = p[i] * w; fftIm[i] = 0;
  }
  fft256();
  for (int b = 0; b < FFT_BANDS; b++) {           // 低频区线性 16 段(bin 1..65,音乐能量主要在这)
    int lo = 1 + b * 4, hi = lo + 4; float m = 0;
    for (int k = lo; k < hi; k++) m += sqrtf(fftRe[k] * fftRe[k] + fftIm[k] * fftIm[k]);
    float v = (m / 4) / FFT_SCALE; if (v > 1) v = 1;
    bandTarget[b] = v;
  }
}

void feedLevel(int16_t* p, int samples) {
  uint32_t sum = 0; int cnt = 0;
  for (int i = 0; i < samples; i += 8) { sum += abs(p[i]); cnt++; }
  float amp = cnt ? (float)sum / cnt : 0;
  float lv = amp / 6000.0f;
  if (lv > levelSmooth) levelSmooth = lv; else levelSmooth = levelSmooth * 0.85f + lv * 0.15f;
  if (amp > beatAvg * 1.6f && amp > 1200) beatHit = true;
  beatAvg = beatAvg * 0.9f + amp * 0.1f;
  computeSpectrum(p, samples);
}

void pumpMp3() {
  while (!mp3Eof && M5Cardputer.Speaker.isPlaying(0) < 2) {
    // 补料:把剩余字节挪到头部,从文件读满滑窗
    if (!fileEof && mp3avail < MP3_INBUF) {
      if (mp3avail && mp3ptr != mp3in) memmove(mp3in, mp3ptr, mp3avail);
      mp3ptr = mp3in;
      int rd = audioFile.read(mp3in + mp3avail, MP3_INBUF - mp3avail);
      if (rd <= 0) fileEof = true; else mp3avail += rd;
    }
    if (mp3avail <= 0) { mp3Eof = true; break; }
    int off = MP3FindSyncWord(mp3ptr, mp3avail);
    if (off < 0) {                                    // 这窗没找到帧头:丢弃(保留尾部几字节防截断)
      int keep = mp3avail > 8 ? 8 : 0;
      mp3ptr += (mp3avail - keep); mp3avail = keep;
      if (fileEof && mp3avail == 0) mp3Eof = true;
      if (fileEof) { mp3Eof = true; }
      continue;
    }
    mp3ptr += off; mp3avail -= off;
    int err = MP3Decode(mp3dec, &mp3ptr, &mp3avail, bufs[bufIdx], 0);
    if (err == ERR_MP3_INDATA_UNDERFLOW || err == ERR_MP3_MAINDATA_UNDERFLOW) {
      if (fileEof) { mp3Eof = true; break; }          // 没更多数据了 → 结束
      break;                                          // 等下次补料(mp3ptr/avail 已保留)
    }
    if (err) { if (mp3avail > 0) { mp3ptr++; mp3avail--; } continue; }   // 坏帧:跳一字节重找
    MP3FrameInfo fi; MP3GetLastFrameInfo(mp3dec, &fi);
    int n = fi.outputSamps;                           // 交织后总 int16 数
    if (n <= 0) continue;
    int16_t* pcm = bufs[bufIdx];
    if (fi.nChans == 2) {                             // 立体声 → 折成单声道(喇叭是单声道)
      int m = n / 2; for (int i = 0; i < m; i++) pcm[i] = (int16_t)(((int)pcm[2 * i] + pcm[2 * i + 1]) / 2);
      n = m;
    }
    feedLevel(pcm, n);
    M5Cardputer.Speaker.playRaw(pcm, n, fi.samprate, false, 1, 0, false);
    bufIdx = (bufIdx + 1) % NUM_BUFS;
  }
}

void pumpAudio() {
  if (segIsMp3) { pumpMp3(); return; }
  while (dataRemaining > 0 && M5Cardputer.Speaker.isPlaying(0) < 2) {
    size_t want = sizeof(bufs[0]);
    if (want > dataRemaining) want = dataRemaining;
    size_t n = audioFile.read((uint8_t*)bufs[bufIdx], want);
    if (n == 0) { dataRemaining = 0; break; }
    dataRemaining -= n;
    feedLevel(bufs[bufIdx], n / 2);                  // 平均幅度 → 驱动画面/重音
    M5Cardputer.Speaker.playRaw(bufs[bufIdx], n / 2, streamRate, false, 1, 0, false);
    bufIdx = (bufIdx + 1) % NUM_BUFS;
  }
}

void togglePause() {
  if (state == ST_PLAYING || state == ST_GAP) {
    pausedSongMs = millis() - letterStart;
    pausedFrom = state; M5Cardputer.Speaker.stop(0); state = ST_PAUSED;
    if (!isSongCard()) { drawPaused(); return; }
    curImg = -1;
    // stop 会丢弃已排队但未出声的 PCM。整曲单段 16bit 单声道 WAV 退回到暂停点，避免每次暂停都跳词。
    if (pausedFrom == ST_PLAYING && segs.size() == 1 && !segIsMp3 && audioFile) {
      uint64_t offset = (uint64_t)pausedSongMs * streamRate / 1000 * 2;
      if (offset < dataBytes - dataRemaining && audioFile.seek(dataStart + offset)) dataRemaining = dataBytes - offset;
    }
  } else if (state == ST_PAUSED) {
    if (isSongCard()) { letterStart = millis() - pausedSongMs; curImg = -1; }
    if (pausedFrom == ST_GAP) { gapStart = millis(); state = ST_GAP; } else state = ST_PLAYING;
    lastFrame = 0;
  }
}

void playDing() { if (dingBuf) M5Cardputer.Speaker.playWav(dingBuf, dingSize, 1, 1, true); }

// 功能提示音(中英),/packs/<包>/_fx/<name>.wav;没有就退回叮
void playFx(const char* name) {
  if (!fxBuf) { playDing(); return; }
  M5Cardputer.Speaker.stop(1);
  File f = SD.open(packRoot + "/_fx/" + name + ".wav");
  if (!f || f.isDirectory()) { if (f) f.close(); playDing(); return; }
  size_t sz = f.size(); if (sz > FXCAP) sz = FXCAP;
  f.read(fxBuf, sz); f.close();
  M5Cardputer.Speaker.playWav(fxBuf, sz, 1, 1, true);
}

void setVol(int v) {
  volume = constrain(v, 30, 255); M5Cardputer.Speaker.setVolume(volume);
  drawVolume(); volOverlayUntil = millis() + 1500;
}

// 左/右键:整体切到上一个/下一个字母(A↔Z 环绕)。无当前字母时,下=A 上=Z
void navLetter(int dir) {
  int base = curLetter ? (curLetter - 'A') : (dir > 0 ? -1 : 26);
  int idx = (base + dir + 26) % 26;
  startLetter('A' + idx);
}

// 数字音频:切到上/下一个(目录内多音频,循环)。默认顺序自动连播,这里是手动跳。
void navSeg(int dir) {
  int n = (int)segs.size();
  if (n < 2) return;
  M5Cardputer.Speaker.stop(0);
  if (audioFile) audioFile.close();
  segIdx = ((int)segIdx + dir + n) % n;
  frameNo = 0; lastFrame = 0; dataRemaining = 0; cycleHold = false; letterStart = millis(); rotIdx = 0; lastSwitch = 0;
  beginSegment();
}

// ---------- 设置菜单(家长用) ----------
// 包的显示名:pack.txt 第1行=默认名;可选 name-en=/name-zh= 行按界面语言覆盖;都没有用目录名。
// 例:第1行"美音·教学" + "name-en=US Teaching" → 中文UI显前者,英文UI显后者(防中文名在ASCII字体下乱码)
String packDisplayName(const String& dir) {
  File f = SD.open(packsBase + "/" + dir + "/pack.txt");
  String def = "", en = "", zh = "";
  if (f && !f.isDirectory()) {
    def = f.readStringUntil('\n'); def.trim();
    while (f.available()) {
      String l = f.readStringUntil('\n'); l.trim();
      if (l.startsWith("name-en=")) en = l.substring(8);
      else if (l.startsWith("name-zh=")) zh = l.substring(8);
    }
  }
  if (f) f.close();
  String pick = uiLang ? (zh.length() ? zh : def) : (en.length() ? en : def);
  return pick.length() ? pick : dir;
}

// 扫描 /packs/ 下所有内容包目录(跳过 _/. 开头,如 _fx 之类)
void scanPacks() {
  packDirs.clear(); packLabels.clear();
  File d = SD.open(packsBase);
  if (d && d.isDirectory()) {
    for (File e = d.openNextFile(); e; e = d.openNextFile()) {
      if (!e.isDirectory()) continue;
      String n = baseName(e.name());
      if (n.startsWith("_") || n.startsWith(".")) continue;
      packDirs.push_back(n);
    }
    d.close();
  }
  std::sort(packDirs.begin(), packDirs.end());
  for (auto& n : packDirs) packLabels.push_back(packDisplayName(n));
}

String curPackDir() { return packRoot.substring(packsBase.length() + 1); }   // 去掉 "<packsBase>/" 前缀

// 熄屏档位显示名(30s / 1min / never)
String screenOffLabel(uint32_t ms) {
  if (ms == 0) return T("never", "永不");
  if (ms % 60000 == 0) return String(ms / 60000) + T("min", "分");
  return String(ms / 1000) + T("s", "秒");
}

// 按 0 在预设档位间轮换熄屏时长,存 NVS
void cycleScreenOff() {
  int idx = 0;
  for (int i = 0; i < SCROFF_N; i++) if (SCROFF_PRESETS[i] == screenOffMs) { idx = i; break; }
  idx = (idx + 1) % SCROFF_N;
  screenOffMs = SCROFF_PRESETS[idx];
  prefs.putUInt("scroff", screenOffMs);
  lastInteract = millis();                           // 调完重置倒计时,别立刻黑
}

// 通用开关弹窗(夜间/动效):顶部选 开/关,下面说明;◀▶ 选,Enter 确定,Del 返回
void drawToggleDialog() {
  auto& d = M5Cardputer.Display;
  d.fillScreen(TFT_BLACK); d.setTextDatum(top_left);
  d.setTextColor(TFT_CYAN, TFT_BLACK);
  if (uiLang) d.setFont(&fonts::efontCN_16); else d.setFont(&fonts::FreeSansBold9pt7b);
  d.drawString(dlgKind == 0 ? T("Night mode", "夜间模式") : T("Motion fx", "动效"), 6, 4);
  // 顶部 开/关 选择(光标指向待定值)
  if (uiLang) d.setFont(&fonts::efontCN_16); else d.setFont(&fonts::Font2);
  d.setTextColor(TFT_GREEN, TFT_BLACK); d.drawString(">", dlgVal ? 2 : 78, 30);
  d.setTextColor(dlgVal ? TFT_GREEN : TFT_YELLOW, TFT_BLACK);  d.drawString(T("on", "开"), 16, 30);
  d.setTextColor(!dlgVal ? TFT_GREEN : TFT_YELLOW, TFT_BLACK); d.drawString(T("off", "关"), 92, 30);
  // 说明
  d.setTextColor(TFT_WHITE, TFT_BLACK);
  if (dlgKind == 0) {
    if (uiLang) { d.drawString("屏全黑只放声音,护眼/睡前", 6, 58);
      d.setTextColor(TFT_YELLOW, TFT_BLACK); d.drawString("要亮屏:重进设置(Fn+Del)", 6, 82); }
    else { d.drawString("Screen off, audio only.", 6, 58);
      d.setTextColor(TFT_YELLOW, TFT_BLACK); d.drawString("Wake: re-open settings.", 6, 82); }
  } else {
    if (uiLang) { d.drawString("字母/图片的轻微动画", 6, 58); d.drawString("关掉则静止,更安静", 6, 82); }
    else { d.drawString("Subtle letter/image motion.", 6, 58); d.drawString("Off = everything static.", 6, 82); }
  }
  d.setTextColor(TFT_DARKGREY, TFT_BLACK);
  if (uiLang) { d.setFont(&fonts::efontCN_16); d.drawString("<,> 选  Enter 确定  Del 返回", 6, 116); }
  else { d.setFont(&fonts::Font0); d.drawString("<,>:choose  Enter:ok  Del:back", 6, 116); }
}

void openToggleDialog(uint8_t kind) {
  pickKind = 4; dlgKind = kind;
  dlgVal = (kind == 0) ? nightMode : animFx;
  drawToggleDialog();
}

// 屏上文本输入(WiFi 名/密码):打字进缓冲,Enter 确定,Del 删字/退
void drawTextInput() {
  auto& d = M5Cardputer.Display;
  d.fillScreen(TFT_BLACK); d.setTextDatum(top_left);
  d.setTextColor(TFT_CYAN, TFT_BLACK);
  if (uiLang) d.setFont(&fonts::efontCN_16); else d.setFont(&fonts::FreeSansBold9pt7b);
  d.drawString(tiStage == 0 ? T("WiFi name", "WiFi 名称") : T("WiFi password", "WiFi 密码"), 6, 4);
  d.setFont(&fonts::FreeSansBold12pt7b);
  d.setTextColor(TFT_GREEN, TFT_BLACK);
  d.drawString(tiBuf + "_", 8, 44);                     // 明文显示(家用,方便核对)
  d.setTextColor(TFT_DARKGREY, TFT_BLACK);
  if (uiLang) { d.setFont(&fonts::efontCN_16); d.drawString("打字  Enter确定  Del删字/退", 6, 116); }
  else { d.setFont(&fonts::Font0); d.drawString("type  Enter:ok  Del:bksp/back", 6, 116); }
}

// WiFi 列表子屏:[+添加] + 已存网络(选中按 Enter 删除)
void openWifiList() {
  pickKind = 6; pickTop = 0; pickSel = 0; pickOpts.clear();
  pickOpts.push_back(T("[+ add WiFi]", "[+ 添加 WiFi]"));
  for (int i = 0; i < apN; i++) pickOpts.push_back(apSsid[i]);
  drawPicker();
}

// ——— 弹窗 picker(选内容包 / 选语言 / SD 卡信息 / WiFi):全屏列表,上下选 + Enter 确定 ———
void drawPicker() {
  if (pickKind == 4) { drawToggleDialog(); return; }
  if (pickKind == 5) { drawTextInput(); return; }
  auto& d = M5Cardputer.Display;
  d.fillScreen(TFT_BLACK); d.setTextDatum(top_left);
  d.setTextColor(TFT_CYAN, TFT_BLACK);
  if (uiLang) d.setFont(&fonts::efontCN_16); else d.setFont(&fonts::FreeSansBold9pt7b);   // 弹窗标题中文也要 CJK 字体
  d.drawString(pickKind == 1 ? T("Pick pack", "选内容包") : pickKind == 2 ? T("Language", "选语言") : pickKind == 6 ? "WiFi" : T("Digit-key audio", "数字键音频"), 6, 3);
  d.setFont(&fonts::efontCN_16);                               // 弹窗恒用 CJK 字体(选项可能含中文/中文项)
  int N = pickOpts.size();
  if (pickSel < pickTop) pickTop = pickSel;
  if (pickSel >= pickTop + SET_VIS) pickTop = pickSel - SET_VIS + 1;
  int y = 24;
  for (int i = pickTop; i < pickTop + SET_VIS && i < N; i++) {
    d.setTextColor(i == pickSel ? TFT_GREEN : TFT_YELLOW, TFT_BLACK);
    d.drawString(String(i == pickSel ? "> " : "  ") + pickOpts[i], 8, y); y += 15;
  }
  if (N > SET_VIS) { int bx = 232, t = 24, h = 88; d.drawRect(bx, t, 4, h, TFT_DARKGREY);
    d.fillRect(bx, t + h * pickTop / N, 4, h * SET_VIS / N + 1, TFT_GREEN); }
  d.setTextColor(TFT_DARKGREY, TFT_BLACK);
  if (uiLang) { d.setFont(&fonts::efontCN_16); d.drawString("↑↓ 移动  Enter 确定  Del 返回", 6, 116); }
  else { d.setFont(&fonts::Font0); d.drawString("up/dn:move  Enter:ok  Del:back", 6, 127); }
}

void openPicker(uint8_t kind) {
  pickKind = kind; pickTop = 0; pickOpts.clear();
  if (kind == 1) {                                   // 选内容包
    for (auto& n : packDirs) pickOpts.push_back(packDisplayName(n));
    if (pickOpts.empty()) { pickKind = 0; return; }
    String cur = curPackDir(); pickSel = 0;
    for (size_t i = 0; i < packDirs.size(); i++) if (packDirs[i] == cur) { pickSel = i; break; }
  } else if (kind == 2) {                            // 选语言
    pickOpts.push_back("English"); pickOpts.push_back("中文");
    pickSel = uiLang;
  } else {                                           // 卡信息:挂载速率 + 数字音频绑定(只读)
    // 挂载速率是卡/触点健康度的直接信号:低于 25M = 曾降速才挂上,提示该清触点或换卡
    pickOpts.push_back(String(T("SD ", "卡速 ")) + String(sdMountHz / 1000000) + "MHz"
                       + (sdMountHz && sdMountHz < 25000000 ? T("  (degraded)", "  (已降速)") : ""));
    size_t audioStart = pickOpts.size();
    for (char c = '0'; c <= '9'; c++) {
      String dir = "/audio/" + String(c);
      if (!SD.exists(dir)) continue;
      File g = SD.open(dir); int cnt = 0; String first = "";
      if (g && g.isDirectory()) {
        for (File f = g.openNextFile(); f; f = g.openNextFile()) {
          String n = baseName(f.name()); if (n.startsWith(".")) continue;
          String ln = n; ln.toLowerCase();
          if (ln.endsWith(".wav") || ln.endsWith(".mp3") || ln.endsWith(".m4a") || ln.endsWith(".flac")) {
            if (cnt == 0) first = n; cnt++;
          }
        }
        g.close();
      }
      if (cnt) pickOpts.push_back(String(c) + " (" + String(cnt) + "): " + first);   // 数字+数量在前,长文件名只截尾
    }
    if (pickOpts.size() == audioStart) pickOpts.push_back(T("(no /audio content)", "(无 /audio 内容)"));  // 只看音频行有没有(首行是卡速,恒存在)
    pickSel = 0;
  }
  drawPicker();
}

void applyPick() {
  if (pickKind == 1) { if (pickSel < (int)packDirs.size()) applyPack(packDirs[pickSel]); }
  else if (pickKind == 2) { uiLang = pickSel; prefs.putUChar("lang", uiLang); }
  pickKind = 0;
}

void handlePickerKeys(Keyboard_Class::KeysState& st) {
  if (pickKind == 4) {                                              // 开关说明弹窗(夜间/动效)
    if (st.del) { pickKind = 0; drawSettings(); return; }           // 取消
    if (st.enter) {                                                 // 确定:应用待定值
      pickKind = 0;
      if (dlgKind == 0) { nightMode = dlgVal; prefs.putBool("night", nightMode);
                          if (nightMode) exitSettings(); else drawSettings(); }   // 夜间开 → 退设置熄屏
      else { animFx = dlgVal; prefs.putBool("animfx", animFx); drawSettings(); }
      return;
    }
    for (auto c : st.word) if (c == ',' || c == '/' || c == ';' || c == '.') { dlgVal = !dlgVal; drawToggleDialog(); return; }
    return;
  }
  if (pickKind == 5) {                                             // 屏上文本输入(WiFi 名/密码)
    if (st.enter) {
      if (tiStage == 0) { tiSsidTmp = tiBuf; tiStage = 1; tiBuf = ""; drawTextInput(); }
      else {
        if (tiSsidTmp.length() && apN < WIFI_MAX) { apSsid[apN] = tiSsidTmp; apPass[apN] = tiBuf; apN++; saveWifiCreds(); startNtp(); }
        openWifiList();
      }
      return;
    }
    if (st.del) { if (tiBuf.length()) { tiBuf.remove(tiBuf.length() - 1); drawTextInput(); } else openWifiList(); return; }
    for (auto c : st.word) if (c >= 32 && c <= 126) tiBuf += c;     // 可见字符进缓冲
    drawTextInput();
    return;
  }
  if (pickKind == 6) {                                             // WiFi 列表:[+添加] / 选网络删除
    if (st.del) { pickKind = 0; drawSettings(); return; }
    int N = pickOpts.size();
    if (st.enter) {
      if (pickSel == 0) { tiStage = 0; tiBuf = ""; tiSsidTmp = ""; pickKind = 5; drawTextInput(); }          // 添加
      else { int i = pickSel - 1; for (int j = i; j < apN - 1; j++) { apSsid[j] = apSsid[j + 1]; apPass[j] = apPass[j + 1]; } if (apN) apN--; saveWifiCreds(); openWifiList(); }   // 删该项
      return;
    }
    for (auto c : st.word) {
      if (c == ';' || c == ',') { pickSel = (pickSel + N - 1) % N; drawPicker(); return; }
      if (c == '.' || c == '/') { pickSel = (pickSel + 1) % N; drawPicker(); return; }
    }
    return;
  }
  if (st.del) { pickKind = 0; drawSettings(); return; }            // 退格 = 取消
  if (st.enter) { applyPick(); drawSettings(); return; }            // Enter = 确定
  int N = pickOpts.size(); if (N == 0) { pickKind = 0; return; }
  for (auto c : st.word) {
    if (c == ';' || c == ',') { pickSel = (pickSel + N - 1) % N; drawPicker(); return; }
    if (c == '.' || c == '/') { pickSel = (pickSel + 1) % N; drawPicker(); return; }
  }
}

void drawSettings() {       // 交互菜单:↑↓ 移动,◀/▶ 改值/打开,退格退出
  if (pickKind) { drawPicker(); return; }
  auto& d = M5Cardputer.Display;
  d.fillScreen(TFT_BLACK); d.setTextDatum(top_left);
  d.setTextColor(TFT_CYAN, TFT_BLACK);
  if (uiLang) d.setFont(&fonts::efontCN_16); else d.setFont(&fonts::FreeSansBold9pt7b);   // 标题中文也要 CJK 字体
  d.drawString(T("SETTINGS", "设置"), 6, 3);
  setMenuFont(&d);
  String packName = packDirs.empty() ? T("(none)", "(无)") : packDisplayName(curPackDir());
  String labels[SET_ROWS] = {            // 语言→内容包→画风→动效→模式→游戏出题→夜间→可视化→熄屏→WiFi→时间同步→U盘→卡信息→重置
    T("language", "语言"), T("pick pack", "内容包"), T("style", "画风"), T("motion fx", "动效"),
    T("mode", "模式"), T("game prompt", "游戏出题"),
    T("night mode", "夜间模式"), T("digit viz", "可视化"), T("screen off", "熄屏"),
    T("WiFi", "WiFi"), T("time sync", "时间同步"),
    T("USB drive", "U盘模式"), T("SD info", "SD 卡信息"), T("reset", "恢复默认"),
    T("battery", "电量"),
  };
  String values[SET_ROWS] = {
    uiLang ? "中文" : "English",
    packName,
    imgStyle == 'A' ? T("pixel", "像素") : T("flat", "扁平"),
    animFx ? T("on", "开") : T("off", "关"),
    playMode == PM_GAME ? T("Game", "游戏") : playMode == PM_STEP ? T("Step", "逐个") : T("Full", "完整"),  // 完整/逐个/游戏
    uiLang ? GPROMPTS[gamePrompt_].zh : GPROMPTS[gamePrompt_].en,   // 游戏出题配方(◀▶ 循环,跳过缺资产的)
    nightMode ? T("on", "开") : T("off", "关"),
    vizName(),
    screenOffLabel(screenOffMs),
    "(" + String(apN) + ")",             // WiFi:已存几个网络;Enter 进列表 加/删
    timeStatus(),                        // 时间同步:已同步时间 / 未同步 / 同步中;Enter 手动同步
    T("off", "关"),                      // U盘:当前不在该模式;Enter 重启进入
    T("view", "查看"),                   // SD 卡信息:Enter 看数字键音频绑定
    T("go", "执行"),                     // 恢复默认:Enter 执行
    (battPct < 0 ? String("--") : (battCharging ? String("+") + battPct + "%" : String(battPct) + "%")),  // 电量:+ 前缀=充电中
  };
  if (selRow < settingsTop) settingsTop = selRow;
  if (selRow >= settingsTop + SET_VIS) settingsTop = selRow - SET_VIS + 1;
  int y = 24;
  for (int i = settingsTop; i < settingsTop + SET_VIS && i < SET_ROWS; i++) {
    bool sel = (i == selRow);
    d.setTextColor(sel ? TFT_GREEN : TFT_YELLOW, TFT_BLACK);
    if (sel) d.drawString(">", 2, y);                    // 选中光标
    d.drawString(labels[i], 14, y);                      // 标签列(左对齐)
    bool cjkVal = false;                                 // 值含非ASCII(如用户包的中文名)→ 英文UI也临时切CJK字体防乱码
    for (size_t k = 0; k < values[i].length(); k++) if ((uint8_t)values[i][k] >= 0x80) { cjkVal = true; break; }
    if (cjkVal && !uiLang) { d.setFont(&fonts::efontCN_16); d.drawString(values[i], 120, y); setMenuFont(&d); }
    else d.drawString(values[i], 120, y);                // 值列(固定 X,整齐成一竖列)
    y += 15;
  }
  if (SET_ROWS > SET_VIS) { int bx = 232, t = 24, h = 88; d.drawRect(bx, t, 4, h, TFT_DARKGREY);
    d.fillRect(bx, t + h * settingsTop / SET_ROWS, 4, h * SET_VIS / SET_ROWS + 1, TFT_GREEN); }
  d.setTextColor(TFT_DARKGREY, TFT_BLACK);
  if (uiLang) { d.setFont(&fonts::efontCN_16); d.drawString("↑↓ 移动  Enter 选择  Del 退出", 6, 116); }
  else { d.setFont(&fonts::Font0); d.drawString("up/dn:move  Enter:select  Del:exit", 6, 127); }
}

// 改当前选中行的值(dir=+1/-1)。pack 行循环切包(原地)
void changeRow(int dir) {
  switch (selRow) {                                    // 顺序对应 drawSettings 的 labels[]
    case 0: openPicker(2); break;                      // 语言 → 弹窗
    case 1: openPicker(1); break;                      // 内容包 → 弹窗
    case 2: imgStyle = (imgStyle == 'A') ? 'B' : 'A'; prefs.putUChar("style", (uint8_t)imgStyle); break;  // 画风(存 NVS 覆盖包默认)
    case 3: openToggleDialog(1); break;                // 动效 → 开关说明弹窗
    case 4: playMode = (playMode + 1) % 3; prefs.putUChar("playmode", playMode); break;  // 模式:完整→逐个→游戏 循环(退设置时若=游戏则进游戏)
    case 5: {                                          // 游戏出题配方:循环到下一个可用配方(缺词音/图的跳过)
      gameAssetProbe();                                // 按当前包能力判定可用性
      for (int n = 0; n < GP_COUNT; n++) {             // 最多绕一圈找到可用的(GP0 恒可用兜底)
        gamePrompt_ = (gamePrompt_ + GP_COUNT + (dir >= 0 ? 1 : -1)) % GP_COUNT;
        if (gPromptOk(gamePrompt_)) break;
      }
      prefs.putUChar("gprompt", gamePrompt_);
      break;
    }
    case 6: openToggleDialog(0); break;                // 夜间模式 → 开关说明弹窗
    case 7: vizMode = (vizMode + 4 + dir) % 4; prefs.putUChar("viz", vizMode); break;  // 可视化
    case 8: cycleScreenOff(); break;                   // 熄屏时长
    case 9: openWifiList(); break;                     // WiFi → 列表子屏(屏上加/删,存 NVS)
    case 10: startNtp(); drawSettings(); break;        // 时间同步 → 手动发起 NTP(状态见值列)
    case 11: prefs.putBool("usbmsc", true); delay(120); ESP.restart(); break;   // U 盘模式
    case 12: openPicker(3); break;                     // SD 卡信息(只读)→ 弹窗
    case 13:                                           // 恢复默认(不动内容包;画风回包默认)
      animFx = true;     prefs.putBool("animfx", true);
      vizMode = 1;       prefs.putUChar("viz", 1);
      screenOffMs = 30000; prefs.putUInt("scroff", 30000);
      nightMode = false; prefs.putBool("night", false);
      uiLang = 0;        prefs.putUChar("lang", 0);
      playMode = PM_FULL; prefs.putUChar("playmode", PM_FULL);
      gameTheme = GT_MOLE; prefs.putUChar("gtheme", GT_MOLE);
      gamePrompt_ = 0;   prefs.putUChar("gprompt", 0);   // 出题配方回默认 GP0
      gameReveal = false;
      // WiFi 凭据必须清:NVS 里是明文密码,"恢复默认"常发生在转手/送人前(隐私;也保证行为=出厂)
      for (int i = 0; i < WIFI_MAX; i++) { prefs.remove(("wssid" + String(i)).c_str()); prefs.remove(("wpass" + String(i)).c_str()); }
      prefs.putUChar("wifin", 0); apN = 0; apIdx = -1; ntpTrying = false;
      prefs.remove("style"); loadPackFps();            // 画风清覆盖 → 回内容包默认
      selRow = 0; settingsTop = 0;
      break;
  }
}

void handleSettingsKeys(Keyboard_Class::KeysState& st) {
  if (pickKind) { handlePickerKeys(st); return; }    // 弹窗打开时优先弹窗
  if (st.del) { exitSettings(); return; }            // 退格 = 退出
  if (st.enter) { changeRow(+1); drawSettings(); return; }   // 回车 = 选择/激活当前项(切换/进弹窗/进U盘)
  for (auto c : st.word) {
    if (c == ';') { selRow = (selRow + SET_ROWS - 1) % SET_ROWS; drawSettings(); return; } // ▲ 上移
    if (c == '.') { selRow = (selRow + 1) % SET_ROWS; drawSettings(); return; } // ▼ 下移
    if (c == ' ') { selRow = (selRow + 1) % SET_ROWS; drawSettings(); return; } // 空格 = 下移
    if (c == ',') { changeRow(-1); drawSettings(); return; }             // ◀ = 改值(循环类反向)/激活
    if (c == '/') { changeRow(+1); drawSettings(); return; }             // ▶ = 改值 / 激活
  }
}

void enterSettings() {
  M5Cardputer.Speaker.stop(0);
  if (audioFile) audioFile.close();
  curLetter = 0; finaleMode = false; finaleStep = 0;
  state = ST_SETTINGS; selRow = 0; settingsTop = 0; pickKind = 0;
  setBright(BRIGHT_ON);
  scanPacks();
  drawSettings();
}

void exitSettings() {
  state = ST_IDLE; curLetter = 0; finaleMode = false; finaleStep = 0;
  cycleHold = false;                                   // 清逐个模式候命残留:curLetter 已清 0,不清它会以空字母每 40ms 重画=黑屏假死
  frameNo = 0; lastFrame = 0;
  if (nightMode) { setBright(0); return; }             // 夜间优先:屏保持黑(游戏要看屏,夜间不进游戏;与开机路径一致)
  if (playMode == PM_GAME) { gameStart(); return; }    // 选了游戏模式 → 退设置即开玩
  drawIdle();
}

// 切包:写 active.txt(先删再写)+ 重载包级资源。不显 OK/不退出(菜单里原地切)
void applyPack(const String& dir) {
  if (SD.exists(packsBase + "/active.txt")) SD.remove(packsBase + "/active.txt");
  File f = SD.open(packsBase + "/active.txt", FILE_WRITE);
  if (f) { f.print(dir); f.close(); }
  packRoot = packsBase + "/" + dir;
  loadPackFps();
  if (dingBuf) { free(dingBuf); dingBuf = nullptr; }
  dingBuf = loadWholeFile(packRoot + "/ding.wav", &dingSize);
  playFx("pack");                                  // 确认音(无则退回叮)
}

const char* vizName() {
  static const char* EN[] = {"none", "spectrum", "radial", "orb"};
  static const char* ZH[] = {"无", "频谱", "环形", "光球"};
  int i = vizMode <= 3 ? vizMode : 1; return uiLang ? ZH[i] : EN[i];
}

// Fn+键改设置后的反馈:在帮助屏里就重画帮助屏,否则弹一条 1.2s 提示(不打断播放)
void flashMsg(const String& m) {
  auto& d = M5Cardputer.Display;
  d.fillScreen(TFT_BLACK); d.setTextDatum(middle_center);
  if (uiLang) d.setFont(&fonts::efontCN_16); else d.setFont(&fonts::FreeSansBold9pt7b);
  d.setTextColor(TFT_CYAN, TFT_BLACK);
  d.drawString(m, 120, 67);
  volOverlayUntil = millis() + 1200;
}
void afterSetting(const String& msg) {
  if (state == ST_SETTINGS) drawSettings(); else flashMsg(msg);
}

// 夜间模式提示:点亮屏幕,告诉用户如何进设置改回;~2.5s 后由 updateDisplay 自动熄回
void drawNightHint() {
  auto& d = M5Cardputer.Display;
  setBright(BRIGHT_ON);
  d.fillScreen(TFT_BLACK); d.setTextDatum(middle_center);
  if (uiLang) d.setFont(&fonts::efontCN_16); else d.setFont(&fonts::FreeSansBold9pt7b);
  d.setTextColor(TFT_CYAN, TFT_BLACK);  d.drawString(T("Night mode", "夜间模式"), 120, 48);
  d.setTextColor(TFT_WHITE, TFT_BLACK); d.drawString(T("Fn + Del = settings", "Fn+Del 进设置"), 120, 80);
  hintUntil = millis() + 2500;
}

// ---------- 游戏模式 ----------
// 出题配方是否在当前资产下可用:需图的看 gImgAvail,词音的看 gCanWord(定义在此处避免 Arduino 原型插序问题)
bool gPromptOk(uint8_t i) {
  if (i >= GP_COUNT) return false;
  const PromptRecipe& r = GPROMPTS[i];
  if (r.showImg && !gImgAvail) return false;
  if (r.aud == GA_WORD && !gCanWord) return false;
  return true;
}
// 某包某字母的词图(w1m00)是否存在(A/B 任一画风即算有);gImgPack 探测用
bool gamePackHasImg(const String& pk, char L) {
  String b = packsBase + "/" + pk + "/" + String(L) + "/";
  return SD.exists(b + "A/w1m00.jpg") || SD.exists(b + "B/w1m00.jpg");
}
// 解析单词图路径(供图包 gImgPack,优先当前画风,缺则另一画风);缺则返回 ""
String gameImgPath(char L, uint8_t n) {
  if (!gImgPack.length()) return "";
  char other = (imgStyle == 'A') ? 'B' : 'A';
  String b = packsBase + "/" + gImgPack + "/" + String(L) + "/";
  String p = b + String(imgStyle) + "/w" + String(n) + "m00.jpg";
  if (SD.exists(p)) return p;
  p = b + String(other) + "/w" + String(n) + "m00.jpg";
  if (SD.exists(p)) return p;
  return "";
}

// 播一个 wav 原子(出题/念键名/念词共用):关旧流→开新流,缺文件退回叮;音频在 loop 的 ST_GAME 分支 pumpAudio 播
void gamePlayAtom(const String& p) {
  M5Cardputer.Speaker.stop(0);
  if (audioFile) audioFile.close();
  dataRemaining = 0; segIsMp3 = false;
  if (SD.exists(p) && openWavStream(p)) bufIdx = 0;
  else playDing();                                    // 包没有该原子(如歌曲包)→ 退回叮,逻辑不挂
}
// 念某字母的"名"原子(错后念键名/GA_NAME 出题/自动重念都用);<字母>/10-name.wav
void gameSay(char L) { gamePlayAtom(packRoot + "/" + String(L) + "/10-name.wav"); }
// 词号→词音路径:1→30-word1 2→40-word2 3→50-word3
String gameWordPath(char L, uint8_t idx) {
  static const char* WORDF[3] = {"/30-word1.wav", "/40-word2.wav", "/50-word3.wav"};
  return packRoot + "/" + String(L) + WORDF[(idx < 1 || idx > 3) ? 0 : idx - 1];
}
// 按当前配方出题念音:GA_NAME 念字母名;GA_WORD 随机挑存在的词(缺则降 word1)。设 gameWordIdx 供埋点(0=念名)
void gameSayPrompt(char L) {
  if (GPROMPTS[gamePrompt_].aud == GA_WORD) {
    uint8_t mask = GWORD_OK[L - 'A'];                   // 只从"以该字母开头"的词里选(X 排除 box)
    uint8_t cand[3], nc = 0;
    for (uint8_t b = 0; b < 3; b++) if (mask & (1 << b)) cand[nc++] = b + 1;
    uint8_t pick = cand[random(nc)];
    if (!SD.exists(gameWordPath(L, pick))) {            // 该词文件缺失(某些包只有部分词)→ 找候选里第一个存在的
      pick = cand[0];
      for (uint8_t i = 0; i < nc; i++) if (SD.exists(gameWordPath(L, cand[i]))) { pick = cand[i]; break; }
    }
    gameWordIdx = pick;
    gamePlayAtom(gameWordPath(L, pick));
  } else { gameWordIdx = 0; gameSay(L); }
}
// 重念当前题(不重新随机选词,复用 gameWordIdx),给"久未按对"脚手架
void gameReSay(char L) {
  if (GPROMPTS[gamePrompt_].aud == GA_WORD) gamePlayAtom(gameWordPath(L, gameWordIdx));
  else gameSay(L);
}
// 能力探测(gameStart / 切包后跑):当前包有无单词音;图能力(优先当前包,否则跨包借第一个有图的包)
void gameAssetProbe() {
  gCanWord  = SD.exists(packRoot + "/A/30-word1.wav");
  gImgPack  = "";
  String cur = curPackDir();
  if (gamePackHasImg(cur, 'A')) gImgPack = cur;        // 当前包自带词图(如 us-kid)→ 就用它
  else {
    if (packDirs.empty()) scanPacks();                 // 开机直入游戏时 packDirs 尚空,补扫一次
    for (auto& d : packDirs) if (gamePackHasImg(d, 'A')) { gImgPack = d; break; }  // 跨包借图(实际=us-kid)
  }
  gImgAvail = gImgPack.length() > 0;
}

// 祝贺音:优先 SD 共享池 _game/congrats-N.wav(可换文件调音),没有就兜底上行琶音
void gameCongrats() {
  M5Cardputer.Speaker.stop(0);
  if (audioFile) audioFile.close();
  dataRemaining = 0; segIsMp3 = false;
  String p = packsBase + "/_game/congrats-" + String(1 + random(3)) + ".wav";
  if (SD.exists(p) && openWavStream(p)) { bufIdx = 0; return; }
  static const int notes[4] = {523, 659, 784, 1047};  // C-E-G-高C
  for (int i = 0; i < 4; i++) { M5Cardputer.Speaker.tone(notes[i], 110); delay(115); }
}

// 温柔错误提示音:_game/wrong-N.wav(软童声+下行铃,不惩罚);没有则兜底软下行音
void gameWrongCue() {
  M5Cardputer.Speaker.stop(0);
  if (audioFile) audioFile.close();
  dataRemaining = 0; segIsMp3 = false;
  String p = packsBase + "/_game/wrong-" + String(1 + random(2)) + ".wav";
  if (SD.exists(p) && openWavStream(p)) { bufIdx = 0; return; }
  M5Cardputer.Speaker.tone(622, 130); delay(135); M5Cardputer.Speaker.tone(466, 180);  // 兜底:温柔下行两音
}

// 画一帧游戏画面(事件驱动:出题/按错/庆祝/切皮时各画一次,不每帧重画)
void gameDraw(uint32_t now) {
  auto& d = M5Cardputer.Display;
  uint16_t bg, accent; const char* skin;
  switch (gameTheme) {
    case GT_GUN:   bg = 0x000C; accent = TFT_RED;   skin = T("Shoot", "打枪");   break;
    case GT_DRIVE: bg = 0x2945; accent = TFT_CYAN;  skin = T("Drive", "开车");   break;
    default:       bg = 0x0260; accent = TFT_GREEN; skin = T("Mole",  "打地鼠"); break;
  }
  bool reward = (gameSub == GS_REWARD);
  bool showImg = GPROMPTS[gamePrompt_].showImg && gameImg.length() && !reward;  // 词图配方:非庆祝时铺全屏词图当题面
  if (showImg) drawJpgFit(gameImg, 0, 0, 240, 135);
  else d.fillScreen(bg);
  if (uiLang) d.setFont(&fonts::efontCN_16); else d.setFont(&fonts::FreeSansBold9pt7b);
  d.setTextDatum(top_left);  d.setTextColor(0x8410, bg); d.drawString(skin, 6, 4);   // 文字带 bg 背景块 → 压在图上仍可读
  d.setTextDatum(top_right);                             // 右上:对/错总数 + 连对(三者分开,连对=一次过才涨、错即断)
  String tally = uiLang ? ("对" + String(gameCorrect) + " 错" + String(gameWrongTotal) + "  连对" + String(gameStreak))
                        : ("OK" + String(gameCorrect) + " X" + String(gameWrongTotal) + "  streak" + String(gameStreak));
  d.drawString(tally, 234, 4);
  bool showL = reward || GPROMPTS[gamePrompt_].showLetter || gameReveal;  // 显大字母?隐字母配方靠念音/reveal
  if (showL || !showImg) {                             // 图模式(无字母)不画大"?",图即题面;否则画字母/"?"
    d.setTextDatum(middle_center);
    d.setFont(&fonts::FreeSansBold24pt7b); d.setTextSize(2);
    d.setTextColor(reward ? TFT_YELLOW : accent, bg);
    char t[2] = {showL ? gameTarget : '?', 0};
    d.drawString(t, 120, 64);
    d.setTextSize(1);
  }
  d.setTextDatum(middle_center);                        // 底部状态行统一居中(上面字形块可能被跳过)
  if (reward) {
    d.setTextColor(TFT_YELLOW, bg); d.setFont(&fonts::FreeSansBold12pt7b);
    d.drawString("* * YAY * *", 120, 118);
  } else if (gameWrong && now < gameHintUntil) {       // 按错:方向提示(目标在左/右);字母只在已亮出(showL)时才泄,否则纯给方向
    int tc = GAME_KEYCOL[gameTarget - 'A'], wc = GAME_KEYCOL[gameWrong - 'A'];
    const char* arrow = (tc < wc) ? "<<<" : (tc > wc) ? ">>>" : "^^^";
    char hb[20];
    if (showL) snprintf(hb, sizeof hb, "%s  %c ?", arrow, gameTarget);  // 已亮字母:方向+字母
    else       snprintf(hb, sizeof hb, "%s  ?", arrow);                 // 未到揭示阈值:只给方向,不泄字母(否则一次错就等于报答案)
    d.setTextColor(TFT_ORANGE, bg); d.setFont(&fonts::FreeSansBold12pt7b);
    d.drawString(hb, 120, 118);
  } else {
    d.setTextColor(0x8410, bg);
    const char *cueEn, *cueZh;
    if (showL)                                     { cueEn = "press this letter!"; cueZh = "按这个字母!"; }
    else if (GPROMPTS[gamePrompt_].aud == GA_WORD) { cueEn = "which letter?";      cueZh = "首字母是?";   }
    else                                           { cueEn = "listen!";            cueZh = "听一听!";     }
    if (uiLang) { d.setFont(&fonts::efontCN_16); d.drawString(cueZh, 120, 118); }
    else { d.setFont(&fonts::FreeSansBold9pt7b); d.drawString(cueEn, 120, 120); }
  }
  drawLowBattBanner((lgfx::LovyanGFX*)&d);             // 低电时游戏也要能看到"请充电"(否则缓冲一到=毫无预兆黑屏)
}

// 出一道题:按配方念音 + 解析词图(音图同源) + 画屏 + 排重念计时
void gamePrompt(uint32_t now) {
  gameSub = GS_WAIT; gameWrong = 0; gameHintUntil = 0; gamePendingSay = 0;
  gameReprompts = 0; gameReveal = false; gameWrongCount = 0;  // 新题复位脚手架(隐字母配方重新藏起答案,错误计数归零)
  gameRepromptAt = now + GAME_REPROMPT_MS;
  gameSayPrompt(gameTarget);                           // 设 gameWordIdx(词模式=念的词号,名模式=0)
  gameImg = "";
  if (GPROMPTS[gamePrompt_].showImg) {                 // 只从"以该字母开头"的词里取图(X 不会取到 box)
    uint8_t mask = GWORD_OK[gameTarget - 'A'], cand[3], nc = 0;
    for (uint8_t b = 0; b < 3; b++) if (mask & (1 << b)) cand[nc++] = b + 1;
    uint8_t want = gameWordIdx ? gameWordIdx : cand[random(nc)];  // 词模式=念的词(同源);名模式随机挑有效词
    gameImg = gameImgPath(gameTarget, want);
    for (uint8_t i = 0; i < nc && !gameImg.length(); i++) gameImg = gameImgPath(gameTarget, cand[i]);  // 缺则试其它有效词图
  }
  gameDraw(now);
}

// 下一题:换个不同字母
void gameNext(uint32_t now) {
  char prev = gameTarget;
  do { gameTarget = 'A' + random(26); } while (gameTarget == prev);
  gamePrompt(now);
}

// 答对:对数+1;仅"本题零错"才续连对(错过的题连对已在按错时清零);庆祝音+YAY,1.3s 后下一题
void gameReward(uint32_t now) {
  gameSub = GS_REWARD;
  gameCorrect++;
  if (gameWrongCount == 0) gameStreak++;               // 一次过 → 连对续;本题错过则连对已=0,不加
  gameTimer = now + 1600;                              // 容下 ~1.45s 祝贺音放完再出下一题
  gameDraw(now);
  gameCongrats();
}

// 进入游戏:探测能力、校验配方、随机首题
void gameStart() {
  state = ST_GAME; setBright(BRIGHT_ON);
  gameAssetProbe();                                    // 探测当前包能力(词音/图)决定配方可用性
  if (!gPromptOk(gamePrompt_)) gamePrompt_ = 0;         // NVS 里的配方在当前卡/包不可用(换卡/换包)→ 静默回退 GP0
  gameStreak = 0; gameCorrect = 0; gameWrongTotal = 0; gameSub = GS_WAIT;
  gameTarget = 'A' + random(26);
  gamePrompt(millis());
}

// 游戏内按键:◀▶ 切皮;字母键判定(对=奖励,错=念错键名+左右提示,零惩罚);全埋点
void gameKey(Keyboard_Class::KeysState& st) {
  uint32_t now = millis();
  gameReprompts = 0;                                  // 娃有动作=重新投入,重念配额重置(含答错后的教学重念)
  for (auto c : st.word) {
    if (c == ',') { gameTheme = (gameTheme + GT_COUNT - 1) % GT_COUNT; prefs.putUChar("gtheme", gameTheme); gameDraw(now); return; }
    if (c == '/' || c == '.') { gameTheme = (gameTheme + 1) % GT_COUNT; prefs.putUChar("gtheme", gameTheme); gameDraw(now); return; }
  }
  if (gameSub == GS_REWARD) return;                   // 庆祝中忽略
  for (auto c : st.word) {
    if (!isalpha((unsigned char)c)) continue;
    char up = toupper(c);
    String gctx = "\",\"m\":" + String(gamePrompt_) + ",\"th\":" + String(gameTheme) + ",\"w\":" + String(gameWordIdx);  // 配方/皮/词号埋点
    if (up == gameTarget) {
      logWrite("\"ev\":\"game\",\"r\":\"ok\",\"t\":\"" + String(gameTarget) + gctx + ",\"streak\":" + String(gameStreak));
      gameReward(now);
    } else {
      gameWrong = up; gameHintUntil = now + 3000;
      gameRepromptAt = now + 2500;                     // 错后:软提示放完,再重念目标(原来还要等念错键名,现已去掉)
      gameWrongTotal++; gameStreak = 0;                // 按错:错数+1、连对立刻断(即时反馈)
      if (++gameWrongCount >= GAME_REVEAL_MISSES) gameReveal = true;  // 错够次数才亮字母(隐字母档才有意义;显字母档本就可见)
      logWrite("\"ev\":\"game\",\"r\":\"miss\",\"t\":\"" + String(gameTarget) + gctx + ",\"k\":\"" + String(up) + "\",\"miss_n\":" + String(gameWrongCount));
      gameWrongCue();                                  // 只留软"哎呀"(不惩罚);暂不朗读"你按了X"(顺带认字待后续再定,见下)
      // gamePendingSay = up;                           // [暂关] 念按到的键=顺带认字,但会打断/泄答案,先隐藏;要恢复取消本行注释即可(gameTick 的播放逻辑仍在)
      gameDraw(now);
    }
    return;
  }
}

// 每帧:庆祝到点进下一题;方向提示过期清掉;久未按对重念目标;低电横幅周期刷新
void gameTick(uint32_t now) {
  // 游戏画面事件驱动,横幅动画/中途触发要自己刷(600ms 与慢闪节奏一致);音量提示等 flashMsg 过期后也要把画面拿回来
  static uint32_t lastBannerMs = 0;
  if (volOverlayUntil && now >= volOverlayUntil) { volOverlayUntil = 0; gameDraw(now); }
  if (lowBattAt && curBright != 0 && now - lastBannerMs >= 600 && now >= volOverlayUntil) {
    lastBannerMs = now; drawLowBattBanner((lgfx::LovyanGFX*)&M5Cardputer.Display);
  }
  if (gameSub == GS_REWARD) { if (now >= gameTimer) gameNext(now); return; }
  if (gamePendingSay && dataRemaining == 0
      && !M5Cardputer.Speaker.isPlaying(0) && !M5Cardputer.Speaker.isPlaying(1)) {  // 错误提示放完 → 念按到的键
    // 通道 1 也要等:兜底音(ding/琶音)走 playWav(ch1)/tone,只看 ch0 会立即触发导致叠音失序
    char k = gamePendingSay; gamePendingSay = 0; gameSay(k); return;
  }
  if (gameWrong && now >= gameHintUntil) { gameWrong = 0; gameDraw(now); }
  if (!gamePendingSay && now >= gameRepromptAt) {     // 自动重念:限 GAME_REPROMPT_MAX 次,没人理就安静(交给熄屏/深睡)
    if (gameReprompts < GAME_REPROMPT_MAX) {
      gameReprompts++; gameReSay(gameTarget);          // 只重念音频重新吸引注意;被动等待绝不亮字母(答案只靠"按错够次数"换,见 gameKey)
    }
    gameRepromptAt = now + GAME_REPROMPT_MS;
  }
}

void handleKeys() {
  if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) return;
  if (!nightMode) setBright(BRIGHT_ON);               // 夜间模式不点亮(按键只放音)
  lastInteract = millis();                            // 任意键唤醒并重置熄屏倒计时
  auto st = M5Cardputer.Keyboard.keysState();
  if (!(state == ST_SETTINGS && pickKind == 5)) {     // 输 WiFi 名/密码时不记键(防密码明文进日志)
    for (auto c : st.word) logKey(c);                 // 数据记录:所有按键(数据全,统计时再过滤)
    if (st.enter) logKeyName("enter");
    if (st.del)   logKeyName("del");
    if (st.fn)    logKeyName("fn");
  }

  // Fn 组合:进设置菜单(全部设置在里面改);Fn+V 唯一快捷=数字播放时快切 viz(与菜单联动同一值)
  if (st.fn) {
    if (st.del) { if (state == ST_SETTINGS) exitSettings(); else { scanPacks(); enterSettings(); } return; }   // Fn+退格 = 开/关菜单
    for (auto c : st.word) {
      char lc = (c >= 'A' && c <= 'Z') ? c + 32 : c;
      if (lc == 'v') { vizMode = (vizMode + 1) % 4; prefs.putUChar("viz", vizMode); afterSetting(String(T("digit viz", "可视化")) + ": " + vizName()); return; }  // Fn+V 快切 viz
      if (c == '/' || c == '?') { if (state != ST_SETTINGS) { scanPacks(); enterSettings(); } return; }   // Fn+? = 设置菜单
    }
    return;                                             // Fn + 其它键 = 忽略
  }
  if (state == ST_SETTINGS) { handleSettingsKeys(st); return; }   // 设置菜单:方向键导航
  if (state == ST_GAME) { gameKey(st); return; }                  // 游戏中:判定 / 切皮(Fn+Del 已在上面拦截=退到设置)
  if (nightMode) {                                    // 夜间模式:普通 Esc/Del → 弹提示(教用户 Fn+Del 进设置改回)
    bool esc = st.del;
    for (auto c : st.word) if (c == '`' || c == 0x1b) esc = true;
    if (esc) { drawNightHint(); return; }
  }

  if (st.enter) { togglePause(); playFx(state == ST_PAUSED ? "pause" : "play"); return; }
  for (auto c : st.word) {
    if (c == ' ') { togglePause(); playFx(state == ST_PAUSED ? "pause" : "play"); return; }
    if (c == ',') { if (curLetter >= '0' && curLetter <= '9') navSeg(-1); else navLetter(-1); return; }  // ◀ 数字时=上一个音频,否则上一个字母
    if (c == '/') { if (curLetter >= '0' && curLetter <= '9') navSeg(+1); else navLetter(+1); return; }  // ▶ 数字时=下一个音频,否则下一个字母
    if (isalpha((unsigned char)c)) {
      char up = toupper(c);
      // 单步循环(简单信息版):同一字母再按 = 下一原子(名→音→词…环绕);换字母或单段包 → 从头
      if (playMode == PM_STEP && up == curLetter && segs.size() > 1) navSeg(+1);
      else startLetter(up);
      return;
    }
    if (isdigit((unsigned char)c)) { startLetter(c); return; }     // 数字键 = 第 c 项歌/音频(/packs/<包>/<数字>/)
    if (c == '=' || c == ']') { setVol(volume + 25); playFx("louder"); return; }   // = 或 ] 放大
    if (c == '-' || c == '[') { setVol(volume - 25); playFx("quieter"); return; }   // - 或 [ 减小
  }
  if (st.space) { togglePause(); playFx(state == ST_PAUSED ? "pause" : "play"); return; }
  // 没分配任务的键(数字/符号):待机时召出表情脸 + 给个表情,娃乱按也有反馈
  if (state == ST_IDLE && !curLetter) {
    static const FaceExpr fun[] = {FX_HAPPY, FX_SURPRISE, FX_WINK};
    startFacePop(millis(), fun[random(3)]);
    lastFrame = 0;
  }
  playDing();
}

// 把 SD /packs 结构打到串口(诊断"按键没反应":看 active.txt、包名、字母/数字目录与文件)
void dumpSDTree(Print& o) {
  o.println("\n==== SD DUMP BEGIN ====");
  File af = SD.open("/packs/active.txt");
  if (af) { String a = af.readStringUntil('\n'); a.trim(); o.println("active.txt=[" + a + "]"); af.close(); }
  else o.println("active.txt MISSING");
  o.println("packRoot=" + packRoot);
  File pr = SD.open("/packs");
  if (!pr || !pr.isDirectory()) { o.println("/packs MISSING!"); o.println("==== SD DUMP END ===="); return; }
  for (File p = pr.openNextFile(); p; p = pr.openNextFile()) {
    String pname = baseName(p.name());
    if (!p.isDirectory()) { o.println("(file) " + pname + "  " + String((unsigned)p.size())); continue; }
    o.println("PACK " + pname + "/");
    File pk = SD.open("/packs/" + pname);
    for (File s = pk.openNextFile(); s; s = pk.openNextFile()) {
      String sname = baseName(s.name());
      if (!s.isDirectory()) { o.println("  " + sname + "  " + String((unsigned)s.size())); continue; }
      File sd2 = SD.open("/packs/" + pname + "/" + sname);
      bool isDigit = (sname.length() == 1 && sname[0] >= '0' && sname[0] <= '9');
      int cnt = 0; String detail = "";
      for (File f = sd2.openNextFile(); f; f = sd2.openNextFile()) {
        cnt++;
        if (isDigit) detail += "      " + baseName(f.name()) + "  " + String((unsigned)f.size()) + "\n";
      }
      sd2.close();
      o.println("  " + sname + "/  (" + String(cnt) + (isDigit ? " files, DIGIT)" : " files)"));
      if (detail.length()) o.print(detail);
    }
    pk.close();
  }
  pr.close();
  // 数字音频新路径:卡根 /audio/<0-9>/
  o.println("-- /audio (digit mp3/wav) --");
  File au = SD.open("/audio");
  if (!au || !au.isDirectory()) o.println("  /audio MISSING");
  else {
    for (File g = au.openNextFile(); g; g = au.openNextFile()) {
      String gn = baseName(g.name());
      if (!g.isDirectory()) continue;
      File gd = SD.open("/audio/" + gn); int c = 0; String det = "";
      for (File f = gd.openNextFile(); f; f = gd.openNextFile()) { c++; det += "      " + baseName(f.name()) + "  " + String((unsigned)f.size()) + "\n"; }
      gd.close();
      o.println("  " + gn + "/  (" + String(c) + ")"); o.print(det);
    }
    au.close();
  }
  o.println("==== SD DUMP END ====");
}

// —— U 盘模式(USB MSC):把 SD 扇区暴露给电脑,当移动盘拖文件 ——
static int32_t mscRead(uint32_t lba, uint32_t offset, void* buffer, uint32_t bufsize) {
  uint32_t s = SD.sectorSize(); if (!s) return -1;
  for (uint32_t x = 0; x < bufsize / s; x++)
    if (!SD.readRAW((uint8_t*)buffer + x * s, lba + x)) return -1;
  return bufsize;
}
static int32_t mscWrite(uint32_t lba, uint32_t offset, uint8_t* buffer, uint32_t bufsize) {
  uint32_t s = SD.sectorSize(); if (!s) return -1;
  for (uint32_t x = 0; x < bufsize / s; x++)
    if (!SD.writeRAW(buffer + x * s, lba + x)) return -1;
  return bufsize;
}
static bool mscStartStop(uint8_t power_condition, bool start, bool load_eject) { return true; }

// 进 U 盘模式:停播放、把 SD 暴露成 USB 盘、画提示屏。退出 = 电脑弹出后按任意键重启
void enterUsbMsc() {
  M5Cardputer.Speaker.stop(0);
  if (audioFile) audioFile.close();
  usbMscActive = true;
  auto& d = M5Cardputer.Display;
  d.fillScreen(TFT_BLACK); d.setTextDatum(top_left);
  d.setFont(&fonts::efontCN_16);
  d.setTextColor(TFT_CYAN, TFT_BLACK);  d.drawString("U 盘模式", 8, 6);
  d.setTextColor(TFT_WHITE, TFT_BLACK); d.drawString("电脑里会多出一个盘,", 8, 34);
  d.drawString("把文件拖进去即可", 8, 56);
  d.setTextColor(TFT_YELLOW, TFT_BLACK);
  d.drawString("完成: 电脑先\"弹出\"盘,", 8, 88);
  d.drawString("再按任意键重启", 8, 110);
  msc.vendorID("Cardputr"); msc.productID("ABC-SD"); msc.productRevision("1.0");
  msc.onRead(mscRead); msc.onWrite(mscWrite); msc.onStartStop(mscStartStop);
  msc.mediaPresent(true);
  msc.begin(SD.numSectors(), SD.sectorSize());
  USB.begin();
}

// ---------- 使用数据记录(P0:先只相对时间;NTP 墙钟为可选层)----------
static String jkey(char c) {                          // 把一个键安全嵌进 JSON 字符串
  if (c == '"') return "\\\"";
  if (c == '\\') return "\\\\";
  if (c >= 32 && c <= 126) return String(c);
  char b[8]; snprintf(b, sizeof b, "\\u%04x", (unsigned char)c); return String(b);
}
static const char* logCtx() {                         // 当前上下文(模式),进日志的 mode 字段
  if (state == ST_SETTINGS) return "menu";
  if (curLetter >= '0' && curLetter <= '9') return "digit";
  return playMode == PM_STEP ? "step" : (playMode == PM_GAME ? "game" : "full");
}
void logWrite(const String& fields) {                 // 外层自动带 boot/ms/(wall);fields=中段
  if (!logFile) return;
  String line = "{\"boot\":" + String(bootCount) + ",\"ms\":" + String(millis());
  if (haveWall) { time_t w = time(nullptr); if (w >= WALL_MIN) line += ",\"wall\":" + String((uint32_t)w); }
  line += "," + fields + "}\n";
  logFile.print(line);
  logFile.flush();                                    // 每条落盘:娃随时断电最多丢一条
}
void logKey(char c)            { logWrite("\"ev\":\"press\",\"mode\":\"" + String(logCtx()) + "\",\"key\":\"" + jkey(c) + "\""); }
void logKeyName(const char* n) { logWrite("\"ev\":\"press\",\"mode\":\"" + String(logCtx()) + "\",\"key\":\"" + String(n) + "\""); }
// ---- WiFi 屏上配置(存 NVS,掉电不丢;成品家长在设备上配,不用碰文件)----
void loadWifiCreds() {                                // 开机从 NVS 载入已存网络 → apSsid/apPass/apN
  apN = 0;
  int n = prefs.getUChar("wifin", 0);
  for (int i = 0; i < n && apN < WIFI_MAX; i++) {
    String s = prefs.getString(("wssid" + String(i)).c_str(), "");
    if (!s.length()) continue;
    apSsid[apN] = s; apPass[apN] = prefs.getString(("wpass" + String(i)).c_str(), ""); apN++;
  }
}
void saveWifiCreds() {
  prefs.putUChar("wifin", apN);
  for (int i = 0; i < apN; i++) {
    prefs.putString(("wssid" + String(i)).c_str(), apSsid[i]);
    prefs.putString(("wpass" + String(i)).c_str(), apPass[i]);
  }
}
void startNtp() {                                     // (重新)发起连网同步;已同步则保留旧时间只刷新
  if (!apN || ntpTrying) return;
  ntpTrying = true; ntpConfigured = false; apIdx = -1; ntpStartMs = millis();
}
String timeStatus() {                                 // 「时间同步」值列状态串
  if (haveWall) {
    time_t t = time(nullptr); struct tm tm; localtime_r(&t, &tm);
    char b[16]; snprintf(b, sizeof b, "%02d-%02d %02d:%02d", tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min);
    return String(b);
  }
  if (!apN) return T("no wifi", "未配");
  if (ntpTrying) return T("syncing", "同步中");
  return T("not synced", "未同步");
}

void pollNtp() {                                      // 非阻塞:连上→configTime→时间有效就写 anchor + 断网省电
  if (!ntpTrying) return;
  if (!ntpConfigured) {
    if (WiFi.status() == WL_CONNECTED) { configTime(8 * 3600, 0, "pool.ntp.org", "time.apple.com"); ntpConfigured = true; ntpStartMs = millis(); return; }   // 东八区,localtime 显本地;time()仍存UTC epoch
    if (apIdx < 0 || millis() - apTryMs > 8000) {      // 首次或当前网络 8s 没连上 → 试下一个
      apIdx++;
      if (apIdx >= apN) { WiFi.disconnect(true); WiFi.mode(WIFI_OFF); ntpTrying = false; return; }   // 都试过,放弃(只相对时间)
      WiFi.disconnect(true); WiFi.mode(WIFI_STA);
      WiFi.begin(apSsid[apIdx].c_str(), apPass[apIdx].c_str());
      apTryMs = millis();
    }
    return;
  }
  time_t now = time(nullptr);
  if (now >= WALL_MIN) {                              // 时间真同步上了
    haveWall = true;
    logWrite("\"ev\":\"clock\",\"src\":\"ntp\"");     // boot+ms+wall 自带 = anchor,回填同步前的数据
    WiFi.disconnect(true); WiFi.mode(WIFI_OFF);       // 同步完断网省电
    ntpTrying = false;
  } else if (millis() - ntpStartMs > 20000) {
    WiFi.disconnect(true); WiFi.mode(WIFI_OFF); ntpTrying = false;
  }
}

void setup() {
  Serial.begin(115200);
  auto cfg = M5.config();
  // M5GFX 0.3.0 认 ADV 要求键盘芯片 TCA8418(I2C 0x34)应答,5 次没应答就退回初代 Cardputer
  // → 键盘走 GPIO 矩阵读法,整机按键失灵。本固件只给 ADV,退路指定成 ADV
  cfg.fallback_board = m5::board_t::board_M5CardputerADV;
  M5Cardputer.begin(cfg, true);
  // 不写死 setRotation(1):M5GFX 0.2.x 是 offset_rotation=0 + 初始 1,0.3.0 改成 offset_rotation=1 + 初始 0,
  // 两版默认都已是横屏;0.3.0 上再设 1 会叠成 2 = 竖屏。只在万一默认竖着时补转
  if (M5Cardputer.Display.width() < M5Cardputer.Display.height()) M5Cardputer.Display.setRotation(1);
  prefs.begin("abc", false);                          // NVS 提前:开机即判夜间模式 / U 盘模式
  bootCount = prefs.getUInt("bootn", 0) + 1; prefs.putUInt("bootn", bootCount);   // 开机计数,日志按 boot 分组
  nightMode = prefs.getBool("night", false);
  uiLang = prefs.getUChar("lang", 0); if (uiLang > 1) uiLang = 0;
  if (nightMode) {
    setBright(0);                                      // 夜间模式:开机直接黑,不亮屏(护眼/睡前)
  } else {
    M5Cardputer.Display.setBrightness(BRIGHT_ON);
    auto& d = M5Cardputer.Display;                     // 开机立刻显 ABC 屏,免黑屏让娃以为没开机(SD 初始化期间也有得看)
    d.fillScreen(TFT_BLACK); d.setTextDatum(middle_center);
    d.setFont(&fonts::FreeSansBold24pt7b); d.setTextSize(1);
    const uint16_t sc[3] = {TFT_RED, TFT_GREEN, TFT_BLUE}; const char* ss = "ABC";
    for (int i = 0; i < 3; i++) { d.setTextColor(sc[i], TFT_BLACK); char b[2] = {ss[i], 0}; d.drawString(b, d.width() / 2 - 60 + i * 60, 50); }
    d.setTextColor(TFT_DARKGREY, TFT_BLACK);
    if (uiLang) { d.setFont(&fonts::efontCN_16); d.drawString("按任意键!", d.width() / 2, 110); }
    else { d.setFont(&fonts::FreeSansBold9pt7b); d.drawString("press any key!", d.width() / 2, 110); }
  }
  M5Cardputer.Speaker.setVolume(volume);
  randomSeed(micros());                               // 表情脸随机:眨眼/动一动/表情键

  canvas.setColorDepth(16);
  haveCanvas = canvas.createSprite(M5Cardputer.Display.width(), M5Cardputer.Display.height());
  coverSprite.setColorDepth(16);
  haveCover = coverSprite.createSprite(78, 78);

  pinMode(LORA_NSS_PIN, OUTPUT); digitalWrite(LORA_NSS_PIN, HIGH);   // 先赶走 SPI 总线上的 LoRa(见 LORA_NSS_PIN 处注释),再动总线
  SPI.begin(SD_SPI_SCK_PIN, SD_SPI_MISO_PIN, SD_SPI_MOSI_PIN, SD_SPI_CS_PIN);
  // SD 挂载:冷启动时卡供电/内部初始化未必就绪,触点也可能瞬时接触不良。
  // 原来只试一次 25MHz、失败就 fatal 死循环 → 把偶发故障放大成"开机报没卡,必须断电重来"(v0.1 起的老问题)。
  // 改为多轮重试 + 逐级降速:25M 对这块板偏激进,marginal 卡/触点降速往往就能过。
  // 成功立即跳出,正常开机零额外延时;只有失败路径才花时间(最坏 ~1s)。降速不影响功能:
  // 音频 24kHz/16bit 单声道只需 ~48KB/s,4MHz SPI 也绰绰有余。
  static const uint32_t SD_FREQ[] = {25000000, 16000000, 10000000, 4000000};
  uint8_t sdTries = 0;
  Serial.printf("\n[SD] ==== boot #%lu 开始挂载 ====\n", (unsigned long)bootCount);
  for (uint8_t round = 0; round < 3 && !sdMountHz; round++) {
    for (uint8_t i = 0; i < sizeof(SD_FREQ) / sizeof(SD_FREQ[0]); i++) {
      sdTries++;
      bool ok = SD.begin(SD_SPI_CS_PIN, SPI, SD_FREQ[i]);
      Serial.printf("[SD] 第%u次 %luMHz -> %s\n", sdTries,
                    (unsigned long)(SD_FREQ[i] / 1000000), ok ? "成功" : "失败");
      if (ok) { sdMountHz = SD_FREQ[i]; break; }
      SD.end();                                        // 失败后必须 end,否则驱动残留状态会让后续重试也失败
      delay(80);                                       // 给卡供电/内部初始化留时间
    }
  }
  if (sdMountHz) {                                     // 成功:打印卡信息,便于比对"好的一次"和"坏的一次"
    Serial.printf("[SD] 挂载成功 @%luMHz  第%u次尝试  类型=%d  容量=%lluMB\n",
                  (unsigned long)(sdMountHz / 1000000), sdTries,
                  (int)SD.cardType(), (unsigned long long)(SD.cardSize() / (1024ULL * 1024ULL)));
  } else {
    Serial.printf("[SD] %u 次全失败,转低层探测卡是否在电气上应答:\n", sdTries);
    sdRawProbe();                                      // 决定性诊断:卡应答 vs 完全无应答
    fatal("No SD card - reseat & reboot");
  }

  if (!SD.exists("/audio")) {                          // 首启脚手架:空卡也给现成结构,免看文档
    SD.mkdir("/audio");
    for (char c = '0'; c <= '9'; c++) SD.mkdir("/audio/" + String(c));
    File r = SD.open("/audio/README.txt", FILE_WRITE);
    if (r) {
      r.print("数字键音频播放器\n\n"
              "把音频放进 0-9 各目录,按对应数字键播放;< / > 切上一首/下一首。\n"
              "支持 mp3 / wav。封面:音频内嵌图,或在目录里放 cover.jpg。\n"
              "标题用文件名,所以文件名起好就是标题。\n");
      r.close();
    }
  }

  if (prefs.getBool("usbmsc", false)) {                // 设置里选了 U 盘模式 → 重启进这里
    prefs.putBool("usbmsc", false);                    // 一次性:清标志,退出重启即回正常
    enterUsbMsc();
    return;                                            // 不再初始化 ABC,停在 U 盘模式
  }

  mp3dec = MP3InitDecoder();                           // 数字音频 mp3 解码器(失败则数字目录只能放 wav)
  // 使用数据记录:日志收进 APP_DIR(不污染卡根);可选 NTP(有 wifi.txt 才连网,非阻塞)
  if (!SD.exists(APP_DIR)) SD.mkdir(APP_DIR);
  logFile = SD.open(String(APP_DIR) + "/log.jsonl", FILE_APPEND);
  logWrite("\"ev\":\"session\",\"mode\":\"boot\"");
  loadWifiCreds();                                      // 已存的 WiFi(NVS,设备上配的)
  String wifiPath = SD.exists(String(APP_DIR) + "/wifi.txt") ? String(APP_DIR) + "/wifi.txt" : "/wifi.txt";  // 优先应用目录,兼容根目录
  if (SD.exists(wifiPath)) {                            // 可选:wifi.txt(SSID/密码交替成对)批量预置/导入
    File wf = SD.open(wifiPath);
    if (wf) {
      while (apN < WIFI_MAX) {
        String s = wf.readStringUntil('\n'); s.trim();
        String p = wf.readStringUntil('\n'); p.trim();
        if (!s.length()) break;
        bool dup = false;                              // 去重:NVS 已有同名 SSID 就跳过——否则每次开机叠加,
        for (int i = 0; i < apN; i++) if (apSsid[i] == s) { dup = true; break; }   // 一次 saveWifiCreds 就把重复写死,6 槽被占满且删除会"复活"
        if (dup) continue;
        apSsid[apN] = s; apPass[apN] = p; apN++;
      }
      wf.close();
    }
  }
  if (apN) { ntpTrying = true; ntpStartMs = millis(); }  // 有网络就由 pollNtp 逐个非阻塞试连同步
  if (SD.exists(String(APP_DIR) + "/packs")) packsBase = String(APP_DIR) + "/packs";   // 内容包:优先应用目录,没有回退 /packs(兼容老卡)
  resolvePack();
  // dumpSDTree(Serial);                              // 诊断用:遍历整卡打串口(上千帧很慢)— 正常启动不跑,需要排查时再开
  loadPackFps();
  dingBuf = loadWholeFile(packRoot + "/ding.wav", &dingSize);
  fxBuf = (uint8_t*)malloc(FXCAP);                    // 功能提示音复用缓冲
  screenOffMs = prefs.getUInt("scroff", 30000);
  animFx = prefs.getBool("animfx", true);
  playMode = prefs.getUChar("playmode", PM_FULL); if (playMode > PM_GAME) playMode = PM_FULL;
  gameTheme = prefs.getUChar("gtheme", GT_MOLE); if (gameTheme >= GT_COUNT) gameTheme = GT_MOLE;
  gamePrompt_ = prefs.getUChar("gprompt", 0); if (gamePrompt_ >= GP_COUNT) gamePrompt_ = 0;  // 出题配方(gameStart 再按当前包能力校验/回退)
  // 画风(imgStyle)不再从 NVS 读:由 loadPackFps() 按内容包 pack.txt 的 style= 决定(默认扁平)
  vizMode = prefs.getUChar("viz", 1); if (vizMode > 3) vizMode = 1;   // 数字可视化:默认声波条(不与标题/数字键重影)
  if (playMode == PM_GAME && !nightMode) gameStart();  // 上次停在游戏模式 → 开机直接进游戏
  else if (!nightMode) drawIdle();                     // 夜间模式开机保持黑屏
  lastInteract = millis();                            // 开机待机也起熄屏倒计时
}

void loop() {
  M5Cardputer.update();
  if (usbMscActive) {                                  // U 盘模式:任意键 → 重启回正常
    if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) { delay(80); ESP.restart(); }
    delay(10); return;
  }
  handleKeys();
  pollNtp();                                          // 非阻塞:有 /wifi.txt 才动,同步完即停
  switch (state) {
    case ST_PLAYING:
      pumpAudio();
      if ((segIsMp3 ? mp3Eof : dataRemaining == 0) && !M5Cardputer.Speaker.isPlaying(0)) {
        if (audioFile) audioFile.close(); gapStart = millis(); state = ST_GAP;
      }
      break;
    case ST_GAP:
      if (millis() - gapStart >= SEG_GAP_MS) {
        if (playMode == PM_STEP && curLetter >= 'A' && curLetter <= 'Z') {  // 单步仅对字母;数字音乐播放器仍顺序连播
          state = ST_IDLE; cycleHold = true; idleSince = millis(); lastInteract = millis();
        } else { segIdx++; beginSegment(); }           // 连播:顺序播下一段

      }
      break;
    case ST_GAME:
      pumpAudio();                                     // 播出题/错键名/祝贺音的流
      gameTick(millis());
      break;
    case ST_IDLE:
    case ST_PAUSED:
    case ST_SETTINGS: break;
  }
  updateDisplay();
  // 设置菜单/暂停屏/游戏 updateDisplay 早退(静态/事件驱动画面),熄屏也会被跳过 → loop 层补通用熄屏检查。
  // 游戏:重念限次后安静,这里到点熄屏(画面保留,任意键亮回),15min 深睡兜底照常。
  if ((state == ST_SETTINGS || state == ST_PAUSED || state == ST_GAME) && screenOffMs > 0 && curBright != 0
      && millis() - lastInteract > screenOffMs) setBright(0);
  pollBattery(millis());

  // === 低电保护(优先于 15min 空闲深睡)===
  // 拔线 + 平滑电压低于 WARN → drawBatteryInto 持续显红横幅提示;缓冲 2min 或跌破 CRIT → 主动深睡自保。
  // 开机 30s 内只提示不关(避开开机瞬态误判)。充电/回升即取消。
  if (!usbMscActive && !battCharging && mvSmooth > 0 && mvSmooth < LOWBATT_WARN_MV) {
    if (lowBattAt == 0) { lowBattAt = millis(); logWrite("\"ev\":\"lowbatt_warn\",\"mv\":" + String(mvSmooth)); }
    bool graceOver = millis() - lowBattAt > LOWBATT_GRACE_MS;
    if ((graceOver || mvSmooth < LOWBATT_CRIT_MV) && millis() - bootMs > 30000) {
      M5Cardputer.Speaker.stop(0); M5Cardputer.Speaker.stop(1);
      if (audioFile) audioFile.close();
      logWrite("\"ev\":\"lowbatt_shutdown\",\"mv\":" + String(mvSmooth));
      if (logFile) logFile.flush();
      setBright(0);
      esp_deep_sleep_start();                                   // 自保:充电后按电源键重启
    }
  } else {
    lowBattAt = 0;                                              // 充电了/电压回升 → 取消提示与计时
  }

  // === 睡眠阶梯(不含 U 盘模式)===
  uint32_t sinceKey = millis() - lastInteract;
  bool isPlaying = (state == ST_PLAYING || state == ST_GAP) || (M5Cardputer.Speaker.isPlaying(0) > 0);

  // Deep sleep:最后按键 15min → 停音(如在播)+ 落日志 + 深睡。唤醒=电源键(硬复位)。
  if (!usbMscActive && sinceKey > DEEP_SLEEP_MS) {
    if (isPlaying) {                                          // 「看护」:走开太久,停当前播放
      M5Cardputer.Speaker.stop(0); M5Cardputer.Speaker.stop(1);
      if (audioFile) audioFile.close();
      state = ST_IDLE; curLetter = 0; segIdx = 0; finaleMode = false;
      logWrite("\"ev\":\"care_stop\",\"reason\":\"idle15\"");
    }
    logWrite("\"ev\":\"deepsleep\"");
    if (logFile) logFile.flush();
    setBright(0);
    esp_deep_sleep_start();                                   // never returns;唤醒=复位从零启动
  }

  // 2026-06-26 砍掉 light sleep:每 200ms 停/启 I2S 会让 ES8311+功放固定 pop(用户实测有爆破音),
  // 且 TinyUSB CDC 每次打盹都掉 → 家长/开发者插 USB 不稳。收益(仅 30s→15min 窗口内的 CPU 空跑)
  // 远小于代价。真正省电靠 (a) 30s 熄背光 + (b) 15min deep sleep 兜底,已足够解决"过夜掉电"痛点。

  delay(1);
}
