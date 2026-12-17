// Orthographic box renderer. Model coordinates are Y up, +Z toward the viewer.
// Input is a list of poses. Use one camera fit for the whole movement.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>
using namespace std;
struct V {
    double x,y,z;
    V operator+(V b) const {return {x+b.x,y+b.y,z+b.z};}
    V operator-(V b) const {return {x-b.x,y-b.y,z-b.z};}
    V operator*(double s) const {return {x*s,y*s,z*s};}
    double dot(V b) const {return x*b.x+y*b.y+z*b.z;}
    V cross(V b) const {return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x};}
    V unit() const {return *this*(1/sqrt(dot(*this)));}
    V rotate(double a,double b,double c) const {
        V p{x,y*cos(a)-z*sin(a),y*sin(a)+z*cos(a)};
        V q{p.x*cos(b)+p.z*sin(b),p.y,p.z*cos(b)-p.x*sin(b)};
        return {q.x*cos(c)-q.y*sin(c),q.x*sin(c)+q.y*cos(c),q.z};
    }
};
const V UP{0,1,0};
struct View {
    V z,x,y;
    View(V dir):z(dir.unit()),x(UP.cross(z).unit()),y(z.cross(x)){}
    V project(V p) const {return {x.dot(p),y.dot(p),z.dot(p)};}
};
const View camera({.48,.30,1}), sun({-.42,1,.68});
struct Face {V p,u,v,n,color;};
using Model=vector<Face>;
struct Bounds {
    double x0=1e4,x1=-1e4,y0=1e4,y1=-1e4;
    void include(V p){
        x0=min(x0,p.x);x1=max(x1,p.x);y0=min(y0,p.y);y1=max(y1,p.y);
    }
    V offset() const {return {(x0+x1)*.5,(y0+y1)*.5,0};}
    double fit(int w,int h) const {return min((w-4)/(x1-x0),(h-4)/(y1-y0));}
};
Model readModel(int count, Bounds& frame, Bounds& light){
    Model faces;
    for(int i=0;i<count;i++){
        V p,angle; double size[3]; unsigned rgb;
        if(scanf("%lf%lf%lf%lf%lf%lf%x%lf%lf%lf",&p.x,&p.y,&p.z,size,size+1,size+2,
                 &rgb,&angle.x,&angle.y,&angle.z)!=10) exit(2);
        V color{double(rgb>>16),double((rgb>>8)&255),double(rgb&255)};
        angle=angle*(acos(-1)/180);
        V axis[3]={{1,0,0},{0,1,0},{0,0,1}};
        for(auto &a:axis) a=a.rotate(angle.x,angle.y,angle.z);
        for(int j=0;j<3;j++) for(int s:{-1,1}){
            V n=axis[j]*s;
            int a=(j+1)%3,b=(j+2)%3;
            V u=axis[a]*size[a],v=axis[b]*size[b];
            V base=p+n*(.5*size[j])-(u+v)*.5;
            faces.push_back({base,u,v,n,color});
            for(V q:{base,base+u,base+v,base+u+v}){
                light.include(sun.project(q)); frame.include(camera.project(q));
            }
        }
    }
    return faces;
}
struct Buffer {
    int w,h; View view; V off; double scale;
    vector<float> depth;
    Buffer(int w,int h,View view,Bounds bounds):w(w),h(h),view(view),off(bounds.offset()),
        scale(bounds.fit(w,h)),depth(w*h,-1e5f){}
    V screen(V world) const {
        V a=(view.project(world)-off)*scale;
        return {a.x+w*.5,h*.5-a.y,a.z};
    }
    // Invert the two screen-space edges to find the surface point for each pixel.
    template<class Paint> void draw(const Model &faces,Paint paint){
        for(const auto &f:faces){
            if(f.n.dot(view.z)<1e-6) continue;
            V p=screen(f.p),u=screen(f.p+f.u)-p,v=screen(f.p+f.v)-p;
            double det=u.x*v.y-u.y*v.x;
            if(abs(det)<1e-6) continue;
            Bounds r;
            for(V a:{p,p+u,p+v,p+u+v}) r.include(a);
            for(int y=max(0,int(r.y0));y<=min(h-1,int(r.y1));y++)
                for(int x=max(0,int(r.x0));x<=min(w-1,int(r.x1));x++){
                    double dx=x+.5-p.x,dy=y+.5-p.y;
                    double a=(dx*v.y-dy*v.x)/det,b=(dy*u.x-dx*u.y)/det;
                    if(a<0||b<0||a>1||b>1) continue;
                    int k=y*w+x;
                    double z=p.z+a*u.z+b*v.z;
                    if(z+.0001<depth[k]) continue;
                    depth[k]=float(z);
                    paint(f,k,a,b);
                }
        }
    }
};
static unsigned hash3(int x,int y,int z){
    unsigned a=(unsigned)x*0x8da6b343u ^ (unsigned)y*0xd8163841u ^ (unsigned)z*0xcb1ab31fu;
    a^=a>>16; a*=0x7feb352du; a^=a>>15; return a;
}
void render(const Model& faces,Bounds frame,Bounds light,int w,int h){
    Buffer map(1024,1024,sun,light),img(w,h,camera,frame);
    map.draw(faces,[](auto&,int,double,double){});
    vector<array<unsigned char,4>> pixels(w*h);
    img.draw(faces,[&](const Face& f,int k,double a,double b){
        V pos=f.p+f.u*a+f.v*b;
        double l=max(0.,f.n.dot(sun.z));
        double shadow=0;
        V tap=map.screen(pos+f.n*.065);
        if(l>.04) for(int y=-2;y<=2;y++) for(int x=-2;x<=2;x++){
            int tx=int(tap.x)+x*2,ty=int(tap.y)+y*2;
            if(tx>=0&&ty>=0&&tx<map.w&&ty<map.h&&map.depth[ty*map.w+tx]>tap.z+3/l)
                shadow+=.04;
        }
        // World-aligned, coarse pigment patches and a narrow highlight on exposed edges.
        V t=(pos-f.n*.01)*1.42;
        int m=hash3(floor(t.x),floor(t.y),floor(t.z))%19;
        double pigment=m<3?-.052:m<6?.047:m==6?.083:0;
        double u=min(a,1-a)*sqrt(f.u.dot(f.u)),v=min(b,1-b)*sqrt(f.v.dot(f.v));
        double edge=clamp((.041-min(u,v))/.041,0.,1.);
        double value=.765+.105*f.n.y+.035*f.n.z+.39*l*(1-.75*shadow)+pigment;
        double warm=l*(1-shadow);
        V c=f.color*value+V{7*warm,2+2*warm,10*(1-warm)}+V{26,25,23}*edge;
        pixels[k]={(unsigned char)clamp(c.x,0.,255.),(unsigned char)clamp(c.y,0.,255.),
                   (unsigned char)clamp(c.z,0.,255.),255};
    });
    // Symmetric depth samples darken creases but leave planar faces alone.
    for(int y=0;y<h;y++) for(int x=0;x<w;x++){
        int k=y*w+x; if(!pixels[k][3])continue;
        double ao=0;
        for(double r:{.12,.32,.73,1.4}){
            int d=max(1,int(img.scale*r));
            if(x<d||y<d||x+d>=w||y+d>=h) continue;
            for(int s:{1,w,1+w,w-1}){
                float a=img.depth[k+s*d]-img.depth[k],b=img.depth[k-s*d]-img.depth[k];
                ao+=clamp((a+b)/d,0.f,1.f);
            }
        }
        for(int i=0;i<3;i++) pixels[k][i]*=1-ao*.020;
    }
    fwrite(pixels.data(),4,pixels.size(),stdout);
}
int main(){
    int w,h,poses,count;
    if(scanf("%d%d%d",&w,&h,&poses)!=3||w<8||h<8||w>4096||h>4096||poses<1)return 1;
    Bounds frame,light;
    vector<Model> models;
    for(int i=0;i<poses;i++){
        if(scanf("%d",&count)!=1||count<1)return 1;
        models.push_back(readModel(count,frame,light));
    }
    for(auto &f:models)render(f,frame,light,w,h);
}
