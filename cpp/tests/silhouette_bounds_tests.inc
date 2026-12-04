// Compare the optional normal-bound rejection with the unchanged full scan.
void silhouette_bounds_probe() {
    using namespace zima::viewer;
    using Segment=std::tuple<QVector3D,QVector3D,std::size_t>;
    std::size_t comparisons{},rejected{};
    const auto compare=[&](const auto& triangles,const auto& blocks,const QVector3D& direction) {
        std::vector<Segment> expected,actual;
        for(const auto& triangle:triangles)
            if(const auto segment=smooth_silhouette_segment(triangle,direction))
                expected.emplace_back((*segment)[0],(*segment)[1],triangle.source_triangle);
        const auto tested=visit_smooth_silhouette_segments(triangles,blocks,direction,
            [&](const auto& a,const auto& b,std::size_t source){actual.emplace_back(a,b,source);});
        require(actual==expected,"Normal bounds changed exact silhouette coordinates, identities or order");
        require(tested<=triangles.size(),"Normal bounds visited a triangle more than once");
        rejected+=triangles.size()-tested;++comparisons;
        return tested;
    };
    std::mt19937 random(93487);
    std::uniform_real_distribution<float> unit(-1,1);
    for(std::size_t count:{0,1,31,32,33,65,257}) {
        std::vector<SmoothSilhouetteTriangle> triangles(count);
        for(std::size_t i=0;i<count;++i) {
            auto& triangle=triangles[i];triangle.source_triangle=i*7+19;
            for(std::size_t j=0;j<3;++j) {
                triangle.points[j]={unit(random)*100,unit(random)*100,unit(random)*100};
                triangle.normals[j]={unit(random),unit(random),unit(random)};
            }
        }
        for(float scale:{1e-30F,1.F,1e30F}) {
            auto scaled=triangles;
            for(auto& triangle:scaled)for(auto& normal:triangle.normals)normal*=scale;
            const auto blocks=smooth_silhouette_blocks(scaled);
            for(int i=0;i<200;++i)compare(scaled,blocks,{unit(random),unit(random),unit(random)});
            for(const auto direction:{QVector3D{},QVector3D{1,0,0},QVector3D{0,-1,0},QVector3D{0,0,1}})
                compare(scaled,blocks,direction);
        }
    }
    // Exactly tangent vertices/edges, signed zero, cancellation and both sides
    // of a tangent direction, including the smallest representable float.
    for(float side:{0.F,-0.F,std::numeric_limits<float>::denorm_min(),
            -std::numeric_limits<float>::denorm_min(),1e-20F,-1e-20F,1e-7F,-1e-7F}) {
        std::vector<SmoothSilhouetteTriangle> triangles(97);
        for(std::size_t i=0;i<triangles.size();++i) {
            auto& t=triangles[i];t.source_triangle=i;
            t.points={QVector3D{0,0,float(i)},QVector3D{1,0,float(i)},QVector3D{0,1,float(i)}};
            t.normals={QVector3D{1,1,side},QVector3D{1,1,-side},QVector3D{1,1,0}};
        }
        const auto blocks=smooth_silhouette_blocks(triangles);
        for(const auto direction:{QVector3D{1,-1,side},QVector3D{1,-1,1},QVector3D{0,0,1}})
            compare(triangles,blocks,direction);
    }
    for(float value:{std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity()}) {
        SmoothSilhouetteTriangle triangle;triangle.normals[1]={value,0,0};
        const auto blocks=smooth_silhouette_blocks(std::span(&triangle,1));
        require(blocks.size()==1&&blocks[0].may_cross({0,1,0}),"Nonfinite normals were incorrectly rejected by bounds");
    }
    std::vector<SmoothSilhouetteTriangle> cylinder;
    for(int angle=0;angle<512;++angle)for(int z=0;z<128;++z) {
        const double a=angle*2*std::numbers::pi/512,b=(angle+1)*2*std::numbers::pi/512;
        const QVector3D na{float(std::cos(a)),float(std::sin(a)),0},nb{float(std::cos(b)),float(std::sin(b)),0};
        const auto pa=na*12+QVector3D(0,0,float(z)),pb=nb*12+QVector3D(0,0,float(z));
        const auto pc=pb+QVector3D(0,0,1),pd=pa+QVector3D(0,0,1);
        cylinder.push_back({{pa,pb,pc},{na,nb,nb},cylinder.size()});
        cylinder.push_back({{pa,pc,pd},{na,nb,na},cylinder.size()});
    }
    const auto blocks=smooth_silhouette_blocks(cylinder);
    for(int angle=0;angle<41;++angle) {
        const double a=angle*.1717;
        const auto tested=compare(cylinder,blocks,{float(std::cos(a)),float(std::sin(a)),.3F});
        require(tested<cylinder.size()/20,"Coherent cylinder normals did not avoid most segment calculations");
    }
    // Tessellator order need not be spatially coherent. Repeated source IDs
    // must not change the original segment order after rejection.
    std::shuffle(cylinder.begin(),cylinder.end(),random);
    for(std::size_t i=0;i<cylinder.size();++i)cylinder[i].source_triangle=i%17;
    const auto shuffled=smooth_silhouette_blocks(cylinder);
    for(int angle=0;angle<41;++angle) {
        const double a=angle*.1717;
        compare(cylinder,shuffled,{float(std::cos(a)),float(std::sin(a)),.3F});
    }
    // Same-size replacement changes normal bounds; clearing has no old ranges.
    for(auto& t:cylinder)for(auto& n:t.normals)n={n.z(),n.x(),n.y()};
    compare(cylinder,smooth_silhouette_blocks(cylinder),{1,.2F,.4F});
    const auto cleared=smooth_silhouette_blocks({});
    require(cleared.empty(),"Cleared geometry retained normal bounds");
    std::cout<<"Silhouette bounds exact comparisons="<<comparisons<<" skipped segment tests="<<rejected<<std::endl;
}
