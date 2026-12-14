// Intersect the actual lines and circular arcs. A half-open endpoint rule
// counts a crossing once and a tangency zero or twice, including at a seam.
namespace {
QList<double> hatchCrossings(const QList<Shape>& curves,QPointF u,double y){
    const auto v=normal(u);
    QList<double> xs;
    for(const auto& edge:curves){
        if(edge.kind==Kind::Line){
            const auto a=edge.points[0],b=edge.points[1];
            const double ya=QPointF::dotProduct(a,v),yb=QPointF::dotProduct(b,v);
            if((ya>y)!=(yb>y))xs<<QPointF::dotProduct(a+(b-a)*((y-ya)/(yb-ya)),u);
            continue;
        }
        const auto center=edge.points[0];
        const double dy=y-QPointF::dotProduct(center,v);
        if(std::abs(dy)>=edge.radius)continue;
        const double dx=std::sqrt(std::max(0.,edge.radius*edge.radius-dy*dy));
        for(auto x:{dx,-dx}){
            const double t=positive(angle(u*x+v*dy)-edge.start);
            if(t<1.e-8||360-t<1.e-8){if(x<0)continue;}
            else if(std::abs(t-edge.span)<1.e-8){if(x>0)continue;}
            else if(t>edge.span)continue;
            xs<<QPointF::dotProduct(center,u)+x;
        }
    }
    std::sort(xs.begin(),xs.end());
    return xs;
}
bool insideLoop(const QList<Shape>& curves,QPointF point){
    const auto xs=hatchCrossings(curves,{1,0},point.y());
    return (std::upper_bound(xs.cbegin(),xs.cend(),point.x())-xs.cbegin())%2;
}
}
QPainterPath hatchStrokes(const Shape& s){
    QPainterPath path;
    if(!s.hatch||s.radius<=eps)return path;
    QList<Shape> edges;
    for(const auto& loop:s.hatch->loops)edges.append(primitives(loop));
    for(int pass=0;pass<(s.name=="ZC_CROSS"?2:1);++pass){
        const auto u=polar(1,s.start+pass*90.),v=normal(u);
        double lo=1.e30,hi=-lo;
        for(const auto& edge:edges)for(const auto p:edge.points){
            const auto y=QPointF::dotProduct(p,v);
            lo=std::min(lo,y-edge.radius);hi=std::max(hi,y+edge.radius);
        }
        const auto y0=QPointF::dotProduct(s.points.first(),v);
        const double first=std::ceil((lo-y0)/s.radius),last=std::floor((hi-y0)/s.radius);
        if(last<first||last-first>50000||std::abs(first)>1.e14||(last-first+1)*edges.size()>5000000)return {};
        for(double k=first;k<=last;++k){
            const double y=y0+k*s.radius;
            const auto xs=hatchCrossings(edges,u,y);
            for(int i=1;i<xs.size();i+=2)if(xs[i]-xs[i-1]>eps){
                path.moveTo(v*y+u*xs[i-1]);path.lineTo(v*y+u*xs[i]);
            }
        }
    }
    return path;
}

// Walk the left face at every half-edge. Circles are split into at least
// two arcs so even isolated holes have an unambiguous DXF bulge path.
std::optional<Shape> hatchRegion(const Drawing& drawing,QPointF pick){
    QList<Shape> curves;
    for(const auto& s:drawing.shapes){
        if(!drawing.layers.value(s.layer).visible||s.kind==Kind::Dimension||s.kind==Kind::Hatch)continue;
        // Annotation blocks contain repeated borders, artwork and construction
        // marks. They never define a material region.
        if(s.kind==Kind::Block&&(s.name.startsWith("ZE-FRAME-")||s.name.startsWith("ZE-TITLE-")||
            s.name.startsWith("ZE-BOM-")||s.name.startsWith("ZC-ARROW-")||s.name.startsWith("ZC-POS-")))continue;
        for(const auto& item:drawing.expand(s)){
            if(!drawing.layers.value(item.layer).visible)continue;
            for(const auto& part:primitives(item))
                if(part.kind==Kind::Line||part.kind==Kind::Circle||part.kind==Kind::Arc)curves<<part;
        }
    }
    if(curves.size()==1&&curves.first().kind==Kind::Circle){
        const auto& circle=curves.first();
        const auto c=circle.points.first(),r=QPointF(circle.radius,0);
        if(length(pick-c)>circle.radius+eps)return {};
        Shape loop{Kind::Polyline,{c+r,c-r}};
        loop.closed=true;loop.bulges={1.,1.};
        auto data=std::make_shared<HatchData>();data->loops<<loop;
        Shape s{Kind::Hatch,{c}};s.hatch=data;return s;
    }
    if(curves.size()>3000)return {};
    QList<QList<double>> cuts;
    QList<QRectF> boxes;
    for(const auto& e:curves){
        cuts.append(e.kind==Kind::Circle?QList<double>{0.,.5,1.}:QList<double>{0.,1.});
        const auto r=QPointF(e.radius,e.radius);
        boxes.append((e.kind==Kind::Line?QRectF(e.points[0],e.points[1]).normalized():
            QRectF(e.points[0]-r,e.points[0]+r)).adjusted(-eps,-eps,eps,eps));
    }
    int hits=0;
    for(int i=0;i<curves.size();++i)for(int j=0;j<i;++j){
        if(!boxes[i].intersects(boxes[j]))continue;
        for(auto p:intersections(curves[i],curves[j])){
            if(++hits>25000)return {};
            for(int id:{i,j}){
                const auto& e=curves[id];
                const auto d=p-e.points[0];
                const double t=e.kind==Kind::Line?length(d)/length(e.points[1]-e.points[0]):
                    positive(angle(d)-e.start)/(e.kind==Kind::Circle?360.:e.span);
                if(t>0.&&t<1.)cuts[id]<<t;
            }
        }
    }
    struct Edge{int from,to;double direction,bulge,segment;bool seen=false;};
    QList<Edge> edges;
    QList<QPointF> nodes;
    QList<QList<int>> outgoing;
    QMultiMap<double,int> byX;
    auto vertex=[&](QPointF p){
        for(auto it=byX.lowerBound(p.x()-eps);it!=byX.end()&&it.key()<=p.x()+eps;++it)
            if(length(nodes[*it]-p)<eps)return *it;
        const auto id=int(nodes.size());nodes<<p;outgoing.append(QList<int>{});byX.insert(p.x(),id);return id;
    };
    for(int i=0;i<curves.size();++i){
        const auto& e=curves[i];auto& ts=cuts[i];std::sort(ts.begin(),ts.end());
        for(int j=1;j<ts.size();++j){
            const auto a=vertex(e.at(ts[j-1])),b=vertex(e.at(ts[j]));if(a==b)continue;
            const double theta=(e.kind==Kind::Circle?360.:e.span)*rad*(ts[j]-ts[j-1]);
            const auto dir=angle(nodes[b]-nodes[a]);
            const double bulge=std::tan(theta*.25),segment=e.radius*e.radius*(theta-std::sin(theta));
            outgoing[a]<<int(edges.size());edges.append({a,b,dir-theta*.5/rad,bulge,segment});
            outgoing[b]<<int(edges.size());edges.append({b,a,dir+180.+theta*.5/rad,-bulge,-segment});
        }
    }
    struct Region{Shape loop;QList<Shape> parts;double area;};
    QList<Region> regions;
    for(int first=0;first<edges.size();++first){
        if(edges[first].seen)continue;
        int k=first;
        Shape loop{Kind::Polyline};loop.closed=true;double area=0.;
        const auto origin=nodes[edges[k].from];
        do{
            auto& e=edges[k];if(e.seen)return {};e.seen=true;
            loop.points<<nodes[e.from];loop.bulges<<e.bulge;
            area+=cross(nodes[e.from]-origin,nodes[e.to]-origin)+e.segment;
            int next=k^1;double best=361.;
            for(int other:outgoing[e.to])if(other!=(k^1)){
                const auto delta=positive(edges[k^1].direction-edges[other].direction);
                if(delta<best){best=delta;next=other;}
            }
            k=next;
        }while(k!=first);
        if(area>eps)regions.append({loop,primitives(loop),area});
    }
    std::sort(regions.begin(),regions.end(),[](const auto& a,const auto& b){return a.area<b.area;});
    for(int i=0;i<regions.size();++i){
        const auto& face=regions[i];if(!insideLoop(face.parts,pick))continue;
        auto data=std::make_shared<HatchData>();data->loops<<face.loop;
        QList<int> holes;
        for(int j=i-1;j>=0;--j){
            const auto probe=regions[j].parts.first().at(.5);
            if(!insideLoop(face.parts,probe))continue;
            if(std::any_of(holes.begin(),holes.end(),[&](int h){return insideLoop(regions[h].parts,probe);}))continue;
            data->loops<<regions[j].loop;holes<<j;
        }
        Shape s{Kind::Hatch,{pick}};s.hatch=data;return s;
    }
    return {};
}
