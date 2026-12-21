// Shared projection, depth test and navigation for CFD solids.
class FlowSolidView:public QWidget {
protected:
    const double initial_yaw,initial_pitch;
    double yaw_,pitch_,zoom_=1.;
    QPointF last_;
    QImage cache_;
    FlowSolidView(QWidget* parent,double yaw,double pitch)
        :QWidget(parent),initial_yaw(yaw),initial_pitch(pitch),yaw_(yaw),pitch_(pitch) {}
    struct Point { double x,y,depth; };
    struct Camera {
        double sy,cy,sp,cp;
        Point operator()(double x,double y,double z) const {
            const double axial=cy*x+sy*z;
            return {cy*z-sy*x,-cp*y-sp*axial,sp*y-cp*axial};
        }
    };
    void invalidate() {cache_={};update();}
    struct Surface {
        // Depth testing keeps the two skins and the end caps in the right
        // order even when looking along the span or from below.
        std::vector<float> depth;
        std::array<QColor,512> palette;
        QColor plain{149,158,168};
        QImage& image;
        int w,h;
        explicit Surface(QImage& cache,bool field):image(cache),w(cache.width()),h(cache.height()) {
            depth.assign(std::size_t(w)*h,-std::numeric_limits<float>::infinity());
            if(!field)plain=QColor(203,224,242);
            if(field)for(int i=0;i<512;++i)palette[i]=viewer::scalar_field_color(i/511.);
        }
        void triangle(Point a,Point b,Point c,double start=-1.,double end=-1.,bool second=false) {
            const double dx=b.x-a.x,dy=b.y-a.y,dz=b.depth-a.depth;
            const double ex=c.x-a.x,ey=c.y-a.y,ez=c.depth-a.depth;
            const double det=dx*ey-dy*ex;
            if(std::abs(det)<1.e-10)return;
            const double nx=dy*ez-dz*ey,ny=dz*ex-dx*ez;
            const double light=.55+.45*std::abs(.36*nx+.4*ny+.84*det)/std::sqrt(nx*nx+ny*ny+det*det);

            const int xmax=std::min(w-1,int(std::max({a.x,b.x,c.x})));
            const int ymax=std::min(h-1,int(std::max({a.y,b.y,c.y})));
            const int xmin=std::max(0,int(std::min({a.x,b.x,c.x})));
            for(int y=std::max(0,int(std::min({a.y,b.y,c.y})));y<=ymax;++y) {
                auto* pixels=reinterpret_cast<QRgb*>(image.scanLine(y));
                for(int x=xmin;x<=xmax;++x) {
                    const double u=((x-a.x)*ey-(y-a.y)*ex)/det;
                    const double v=(dx*(y-a.y)-dy*(x-a.x))/det;
                    if(u< -1.e-9||v< -1.e-9||u+v>1.+1.e-9)continue;
                    const auto d=float(a.depth+u*dz+v*ez);
                    auto& z=depth[std::size_t(y)*w+x];
                    if(d<=z)continue;
                    z=d;
                    const auto color=start<0.?plain:
                        palette[std::clamp(int(start+(end-start)*(second?u+v:v)+.5),0,511)];
                    pixels[x]=qRgb(int(light*color.red()),int(light*color.green()),int(light*color.blue()));
                }
            }
        }
    };
    void mousePressEvent(QMouseEvent* e) override {
        if(e->button()==Qt::MiddleButton||e->button()==Qt::LeftButton)last_=e->position();
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        if(e->buttons()&(Qt::MiddleButton|Qt::LeftButton)) {
            auto delta=e->position()-last_;last_=e->position();
            yaw_+=delta.x()*.008;pitch_=std::clamp(pitch_+delta.y()*.008,-1.57,1.57);
            invalidate();
        }
    }
    void mouseDoubleClickEvent(QMouseEvent* e) override {
        if(e->button()==Qt::LeftButton){yaw_=initial_yaw;pitch_=initial_pitch;zoom_=1.;invalidate();}
    }
    void wheelEvent(QWheelEvent* e) override {
        zoom_=std::clamp(zoom_*std::exp(e->angleDelta().y()*.001),.5,4.);
        invalidate();e->accept();
    }
    void resizeEvent(QResizeEvent*) override {invalidate();}
};
