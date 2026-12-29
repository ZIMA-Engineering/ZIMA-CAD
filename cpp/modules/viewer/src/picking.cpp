#include <zima/viewer/fem_symbol.hpp>
#include <zima/kernel/transition_edge_display.hpp>
#include <zima/kernel/axis_display.hpp>
#include <zima/kernel/solid_state_ancestry.hpp>
#include <zima/viewer/picking.hpp>
#include <zima/kernel/figure_display.hpp>
#include <zima/viewer/feature_ownership.hpp>
#include <zima/kernel/boolean_face_ancestry.hpp>

#include <algorithm>
#include <bit>
#include <cmath>
#include <chrono>
#include <limits>
#include <iterator>
#include <map>
#include <mutex>
#include <set>
#include <tuple>
#include <string_view>
#include <unordered_set>
#include <numeric>
#include <stdexcept>
#include <cstdio>
#include <cstdlib>
#include <charconv>

namespace zima::viewer {
namespace {

using Vec3 = zima::kernel::Vec3;

using FaceIdentity = std::tuple<std::string_view,std::string_view,std::string_view>;
struct IdentityHash {std::size_t operator()(const FaceIdentity& value) const {
    std::size_t seed{};
    const auto combine = [&](std::string_view field) {
        seed ^= std::hash<std::string_view>{}(field) + 0x9e3779b9 + (seed << 6) + (seed >> 2);
    };
    combine(std::get<0>(value)); combine(std::get<1>(value)); combine(std::get<2>(value));
    return seed;
}};

Vec3 subtract(const Vec3& left, const Vec3& right) {
    return {left.x - right.x, left.y - right.y, left.z - right.z};
}

Vec3 add_scaled(const Vec3& origin, const Vec3& direction, double scale) {
    return {origin.x + direction.x * scale, origin.y + direction.y * scale,
            origin.z + direction.z * scale};
}

Vec3 cross(const Vec3& left, const Vec3& right) {
    return {
        left.y * right.z - left.z * right.y,
        left.z * right.x - left.x * right.z,
        left.x * right.y - left.y * right.x,
    };
}

double dot(const Vec3& left, const Vec3& right) {
    return left.x * right.x + left.y * right.y + left.z * right.z;
}

double length(const Vec3& value) {
    return std::sqrt(dot(value, value));
}

std::string source_face_owner(const kernel::FaceReference& face) {
    return original_face_owner(face);
}

std::optional<double> triangle_hit(const kernel::ViewerMesh& mesh,std::size_t triangle,
        const Vec3& origin,const Vec3& direction) {
    constexpr double epsilon=1.e-9;
    if(triangle>=mesh.triangles.size()/3)return {};
    const auto first=mesh.triangles[triangle*3],second=mesh.triangles[triangle*3+1],third=mesh.triangles[triangle*3+2];
    if(first>=mesh.vertices.size()||second>=mesh.vertices.size()||third>=mesh.vertices.size())return {};
    const auto& a=mesh.vertices[first];
    const auto edge_one=subtract(mesh.vertices[second],a),edge_two=subtract(mesh.vertices[third],a);
    const auto h=cross(direction,edge_two);const double determinant=dot(edge_one,h);
    if(std::abs(determinant)<epsilon)return {};
    const double inverse=1./determinant;const auto s=subtract(origin,a);
    const double u=inverse*dot(s,h);if(u<0||u>1)return {};
    const auto q=cross(s,edge_one);const double v=inverse*dot(direction,q);
    if(v<0||u+v>1)return {};
    const double distance=inverse*dot(edge_two,q);
    return distance>epsilon?std::optional<double>{distance}:std::nullopt;
}

bool datum_face(const kernel::FaceReference& face) {
    return face.semantic_key=="plane"||face.semantic_key=="plane:end"||face.semantic_key.starts_with("origin:plane:");
}

// The same display triangles establish visibility and carry the selected
// exact face identity. No original/untrimmed skin is an occluder or a hit.
std::vector<PickCandidate> visible_surface_candidates(const kernel::ViewerMesh& mesh,
        const Vec3& origin,const Vec3& direction,const PickingIndex* index,
        const ReferencePickQuery& query) {
    double nearest=INFINITY,limit=INFINITY;
    const double ray_length=length(direction);
    if(!std::isfinite(ray_length)||ray_length<=0)return {};
    // Alternative triangulations of a coincident surface can differ by a few
    // floating-point rounding units in ray depth. Preserve every occurrence in
    // that display-depth tie; this never changes exact reference geometry or
    // its modeling tolerance. Separate rear surfaces still terminate traversal.
    const double coordinate_scale=std::max({1.,std::abs(origin.x),std::abs(origin.y),std::abs(origin.z)});
    const auto depth_tolerance=[&](double distance) {
        return std::max(1.e-9/ray_length,64*std::numeric_limits<double>::epsilon()*
            (coordinate_scale/ray_length+std::abs(distance)));
    };
    std::vector<PickCandidate> result;
    const auto visit=[&](std::size_t triangle) {
        if(triangle<mesh.triangle_references.size()&&datum_face(mesh.triangle_references[triangle]))return;
        const double alpha=query.surface_alpha?query.surface_alpha(triangle):1.;
        if(alpha<=0)return;
        const auto hit=triangle_hit(mesh,triangle,origin,direction);
        if(!hit||*hit>limit)return;
        if(!query.occluded_faces&&alpha>=1.&&*hit<nearest) {
            nearest=*hit;limit=nearest+depth_tolerance(nearest);
        }
        result.push_back({triangle,*hit,
            triangle<mesh.triangle_references.size()?mesh.triangle_references[triangle]:kernel::FaceReference{}});
    };
    if(index)index->visit_triangles(origin,direction,limit,visit);
    else for(std::size_t i=0;i<mesh.triangles.size()/3;++i)visit(i);
    std::erase_if(result,[&](const auto& hit){return hit.distance>limit;});
    std::sort(result.begin(),result.end(),[](const auto& a,const auto& b){
        return std::tie(a.distance,a.triangle)<std::tie(b.distance,b.triangle);
    });
    // Depth is primary across components. Within a numerical coincidence use
    // native scene traversal order, not tiny ray-arithmetic differences that
    // can exchange the first offered occurrence as the pointer moves. Group
    // before sorting ties: an epsilon comparator alone is not transitive.
    for(std::size_t first=0;first<result.size();) {
        auto last=first+1;
        const auto end_depth=result[first].distance+depth_tolerance(result[first].distance);
        while(last<result.size()&&result[last].distance<=end_depth)++last;
        std::sort(result.begin()+first,result.begin()+last,[](const auto& a,const auto& b){return a.triangle<b.triangle;});
        first=last;
    }
    std::vector<PickCandidate> unique;
    for(auto& hit:result)if(std::ranges::none_of(unique,[&](const auto& other){return other.reference==hit.reference;}))unique.push_back(std::move(hit));
    return unique;
}

// Edge/point visibility only needs one blocking triangle before the support,
// not the nearest surface along an infinite ray. A negative bound terminates
// traversal after an actual triangle hit; conservative boxes cannot hide it.
std::optional<std::size_t> occluding_surface(const kernel::ViewerMesh& mesh,
        const Vec3& origin,const Vec3& direction,const PickingIndex* index,double maximum) {
    std::optional<std::size_t> result;
    const auto visit=[&](std::size_t triangle) {
        if(maximum<0)return;
        if(triangle<mesh.triangle_references.size()&&datum_face(mesh.triangle_references[triangle]))return;
        if(const auto hit=triangle_hit(mesh,triangle,origin,direction);hit&&*hit<maximum) {
            result=triangle;maximum=-1.;
        }
    };
    if(index)index->visit_triangles(origin,direction,maximum,visit);
    else for(std::size_t i=0;i<mesh.triangles.size()/3&&!result;++i)visit(i);
    return result;
}

// Reuse proven occluders across nearby cursor rays. Screen cells only locate
// candidate triangles; every rejection still requires the exact ray/triangle
// test. A miss, capacity limit or perspective-plane crossing uses the full BVH.
struct OcclusionWitnesses {
    const kernel::ViewerMesh& mesh;
    Vec3 origin,forward,u,v;
    bool perspective{};
    double tolerance{},cell{};
    std::array<std::vector<std::size_t>,1024> cells;
    std::unordered_set<std::size_t> indexed;
    std::vector<std::size_t> recent;
    std::size_t entries{};
    OcclusionWitnesses(const kernel::ViewerMesh& geometry,Vec3 at,Vec3 direction,
            double radius,const std::optional<Vec3>& eye)
        :mesh(geometry),origin(eye.value_or(at)),perspective(bool(eye)),tolerance(radius) {
        const auto size=length(direction);forward=size>0?add_scaled({},direction,1./size):Vec3{0,0,-1};
        u=cross(forward,std::abs(forward.z)<.9?Vec3{0,0,1}:Vec3{0,1,0});
        u=add_scaled({},u,1./length(u));v=cross(forward,u);
    }
    std::optional<std::array<double,2>> project(Vec3 point) const {
        const auto relative=subtract(point,origin);
        const auto depth=perspective?dot(relative,forward):1.;
        if(depth<=1.e-12)return {};
        return std::array{dot(relative,u)/depth,dot(relative,v)/depth};
    }
    void index(std::size_t triangle) {
        if(cell<=0||entries>=65536||indexed.contains(triangle))return;
        std::array<double,2> low{INFINITY,INFINITY},high{-INFINITY,-INFINITY};
        for(std::size_t corner=0;corner<3;++corner) {
            const auto vertex=mesh.triangles[triangle*3+corner];
            if(vertex>=mesh.vertices.size())return;
            const auto p=project(mesh.vertices[vertex]);if(!p)return;
            for(int axis=0;axis<2;++axis) {low[axis]=std::min(low[axis],(*p)[axis]/cell);high[axis]=std::max(high[axis],(*p)[axis]/cell);}
        }
        if(high[0]<-16||high[1]<-16||low[0]>=16||low[1]>=16)return;
        const auto bound=[](double x){return int(std::floor(std::clamp(x,-16.,15.)))+16;};
        const int x0=bound(low[0]),x1=bound(high[0]),y0=bound(low[1]),y1=bound(high[1]);
        for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){cells[y*32+x].push_back(triangle);++entries;}
        indexed.insert(triangle);
    }
    void remember(std::size_t triangle) {
        index(triangle);
        if(std::ranges::find(recent,triangle)!=recent.end())return;
        if(recent.size()==16)recent.erase(recent.begin());
        recent.push_back(triangle);
    }
    bool blocks(Vec3 point,Vec3 ray_origin,Vec3 direction,double maximum) {
        if(cell<=0&&tolerance>0) {
            const auto depth=perspective?dot(subtract(point,origin),forward):1.;
            if(depth>1.e-12) {
                cell=tolerance/(8.*depth);
                for(const auto triangle:recent)index(triangle);
            }
        }
        const auto hit=[&](std::size_t triangle) {
            const auto at=triangle_hit(mesh,triangle,ray_origin,direction);return at&&*at<maximum;
        };
        if(cell>0)if(const auto p=project(point)) {
            const auto x=(*p)[0]/cell,y=(*p)[1]/cell;
            if(x>=-16&&x<16&&y>=-16&&y<16)
                for(const auto triangle:cells[(int(std::floor(y))+16)*32+int(std::floor(x))+16])
                    if(hit(triangle))return true;
        }
        for(auto at=recent.rbegin();at!=recent.rend();++at)if(hit(*at))return true;
        return false;
    }
};

}  // namespace

struct PickingIndex::Impl {
    struct Box {
        std::array<double,3> low{INFINITY,INFINITY,INFINITY}, high{-INFINITY,-INFINITY,-INFINITY};
        bool operator==(const Box& other) const {
            for(int i=0;i<3;++i)
                if(std::bit_cast<std::uint64_t>(low[i])!=std::bit_cast<std::uint64_t>(other.low[i])||
                   std::bit_cast<std::uint64_t>(high[i])!=std::bit_cast<std::uint64_t>(other.high[i]))return false;
            return true;
        }
        void add(const Vec3& p) {
            const std::array value{p.x,p.y,p.z};
            for(int i=0;i<3;++i){low[i]=std::min(low[i],value[i]);high[i]=std::max(high[i],value[i]);}
        }
        void add(const Box& b) {for(int i=0;i<3;++i){low[i]=std::min(low[i],b.low[i]);high[i]=std::max(high[i],b.high[i]);}}
        bool finite() const {for(int i=0;i<3;++i)if(!std::isfinite(low[i])||!std::isfinite(high[i])||low[i]>high[i])return false;return true;}
        double entry(const Vec3& origin,const Vec3& direction,double tolerance) const {
            const std::array o{origin.x,origin.y,origin.z},d{direction.x,direction.y,direction.z};
            double first=0,last=INFINITY;
            for(int i=0;i<3;++i) {
                // Broad phase is conservative; exact existing tests own tolerance.
                const double pad=std::max(0.,tolerance)+1e-7+64*std::numeric_limits<double>::epsilon()*
                    std::max({1.,std::abs(low[i]),std::abs(high[i]),std::abs(o[i])});
                if(d[i]==0){if(o[i]<low[i]-pad||o[i]>high[i]+pad)return INFINITY;continue;}
                auto a=(low[i]-pad-o[i])/d[i],b=(high[i]+pad-o[i])/d[i];
                if(a>b)std::swap(a,b);first=std::max(first,a);last=std::min(last,b);
                if(first>last)return INFINITY;
            }
            return first;
        }
        bool hit(const Vec3& o,const Vec3& d,double tolerance) const {return entry(o,d,tolerance)!=INFINITY;}
    };
    struct Item {Box box;std::size_t index;};
    struct Tree {
        struct Node {Box box;std::size_t begin,end,left{},right{};};
        std::vector<Item> items;std::vector<Node> nodes;
        void visit(const Vec3& o,const Vec3& d,double& maximum,std::size_t limit,
                const std::function<void(std::size_t)>& visitor) const {
            if(nodes.empty()||limit==0)return;
            const auto walk=[&](auto&& self,std::size_t slot)->void {
                const auto& node=nodes[slot];
                const auto distance=node.box.entry(o,d,0);
                if(!std::isfinite(distance)||distance>maximum)return;
                if(node.left) {
                    auto first=node.left,second=node.right;
                    if(nodes[first].box.entry(o,d,0)>nodes[second].box.entry(o,d,0))std::swap(first,second);
                    self(self,first);self(self,second);
                } else {
                    std::array<std::pair<double,std::size_t>,16> near;std::size_t count=0;
                    for(auto i=node.begin;i<node.end;++i) {
                        const auto& item=items[i];const auto at=item.box.entry(o,d,0);
                        if(item.index<limit&&std::isfinite(at)&&at<=maximum)near[count++]={at,item.index};
                    }
                    std::sort(near.begin(),near.begin()+count);
                    for(std::size_t i=0;i<count&&near[i].first<=maximum;++i)visitor(near[i].second);
                }
            };
            walk(walk,0);
        }
        bool matches(const Tree& unsorted,std::size_t offset=0) const {
            if(items.size()<unsorted.items.size())return false;
            // Clearing a scene must release its index. Rebuild a much smaller
            // prefix as well, instead of keeping a large retired tree alive.
            if(unsorted.items.empty()||items.size()-unsorted.items.size()>unsorted.items.size())return false;
            // Dense prefixes cover ordinary face packets. A sparse prefix
            // conservatively rebuilds instead of allocating an identity map.
            // History rollback may remove a suffix. The retained tree can
            // still cull its unchanged prefix; query excludes every old tail.
            std::size_t matched=0;
            for(const auto& item:items) {
                if(item.index<offset||item.index-offset>=unsorted.items.size())continue;
                const auto& next=unsorted.items[item.index-offset];
                if(next.index!=item.index||next.box!=item.box)return false;
                ++matched;
            }
            return matched==unsorted.items.size();
        }
        bool unchanged_prefix_of(const Tree& unsorted) const {
            // Bound the supplement by the base size. Larger changes rebuild
            // one balanced tree, so repeated insertions cannot grow a chain.
            if(items.empty()||items.size()>=unsorted.items.size()||
                    unsorted.items.size()-items.size()>items.size())return false;
            for(const auto& item:items) {
                if(item.index>=items.size())return false;
                const auto& next=unsorted.items[item.index];
                if(next.index!=item.index||next.box!=item.box)return false;
            }
            return true;
        }
        std::size_t build(std::size_t begin,std::size_t end) {
            const auto slot=nodes.size();nodes.push_back({{},begin,end});
            for(auto i=begin;i<end;++i)nodes[slot].box.add(items[i].box);
            if(end-begin<=16)return slot;
            int axis=0;for(int i=1;i<3;++i)if(nodes[slot].box.high[i]-nodes[slot].box.low[i]>
                nodes[slot].box.high[axis]-nodes[slot].box.low[axis])axis=i;
            const auto middle=begin+(end-begin)/2;
            std::nth_element(items.begin()+begin,items.begin()+middle,items.begin()+end,[axis](const auto& a,const auto& b){
                return a.box.low[axis]*.5+a.box.high[axis]*.5<b.box.low[axis]*.5+b.box.high[axis]*.5;});
            const auto left=build(begin,middle),right=build(middle,end);
            nodes[slot].left=left;nodes[slot].right=right;return slot;
        }
        std::vector<std::size_t> query(const Vec3& o,const Vec3& d,double tolerance,
                const std::vector<std::size_t>& uncullable,std::size_t retained_limit) const {
            auto result=uncullable;
            if(retained_limit==0)return result;
            if(!std::isfinite(o.x)||!std::isfinite(o.y)||!std::isfinite(o.z)||
               !std::isfinite(d.x)||!std::isfinite(d.y)||!std::isfinite(d.z)||!std::isfinite(tolerance)) {
                for(const auto& item:items)if(item.index<retained_limit)result.push_back(item.index);
            } else if(!nodes.empty()) {
                std::vector<std::size_t> stack{0};
                while(!stack.empty()) {
                    const auto slot=stack.back();stack.pop_back();const auto& node=nodes[slot];
                    if(!node.box.hit(o,d,tolerance))continue;
                    if(node.left){stack.push_back(node.right);stack.push_back(node.left);}
                    else for(auto i=node.begin;i<node.end;++i)if(items[i].index<retained_limit&&items[i].box.hit(o,d,tolerance))result.push_back(items[i].index);
                }
            }
            // Existing scan order breaks equal-depth ties. Tree order is private.
            std::sort(result.begin(),result.end());return result;
        }
    };
    struct Trees {
        std::shared_ptr<const Tree> base,tail;
        std::size_t split=std::numeric_limits<std::size_t>::max();
        std::size_t limit=std::numeric_limits<std::size_t>::max();
        std::vector<std::size_t> query(const Vec3& origin,const Vec3& direction,double tolerance,
                const std::vector<std::size_t>& uncullable) const {
            auto result=base->query(origin,direction,tolerance,uncullable,std::min(split,limit));
            if(tail) {
                const auto extra=tail->query(origin,direction,tolerance,{},limit);
                const auto boundary=result.size();result.insert(result.end(),extra.begin(),extra.end());
                std::inplace_merge(result.begin(),result.begin()+boundary,result.end());
            }
            return result;
        }
    };
    Trees triangles,edges;
    struct TriangleGroups {
        std::vector<Box> boxes;
        std::vector<std::pair<std::size_t,std::size_t>> ranges;
        mutable std::mutex fine_mutex;
        mutable std::vector<std::shared_ptr<const Tree>> fine;
        const Tree& fine_tree(std::size_t region) const {
            std::scoped_lock lock(fine_mutex);
            auto& cached=fine[region];
            if(!cached) {
                auto tree=std::make_shared<Tree>();
                const auto [begin,end]=ranges[region];tree->items.reserve(end-begin);
                for(auto triangle=begin;triangle<end;++triangle)tree->items.push_back({boxes[triangle],triangle});
                tree->build(0,tree->items.size());cached=std::move(tree);
            }
            return *cached;
        }
    };
    std::shared_ptr<const TriangleGroups> triangle_groups;
    std::vector<std::size_t> triangle_uncullable,edge_uncullable;
    std::vector<kernel::FaceReference> faces;
    std::size_t tree_build_count{};
    std::size_t edge_count{};
    static constexpr std::size_t point_block=64;
    std::vector<Box> point_bounds;
    std::size_t point_count{};
    bool occurrence_regions{};
};

PickingIndex::PickingIndex(const kernel::ViewerMesh& mesh,
        std::size_t dynamic_edge_begin,std::size_t dynamic_triangle_begin,
        const PickingIndex* previous) {
    auto data=std::make_shared<Impl>();
    data->edge_count=mesh.edges.size();
    // Assembly points from each occurrence are consecutive. Bound small
    // runs in packet order, keeping the original tie order and exact test.
    if(mesh.points.size()>=256) {
        data->point_count=mesh.points.size();
        data->point_bounds.resize((mesh.points.size()+Impl::point_block-1)/Impl::point_block);
        for(std::size_t i=0;i<mesh.points.size();++i)
            data->point_bounds[i/Impl::point_block].add(mesh.points[i].position);
    }
    auto triangles=std::make_shared<Impl::Tree>(),edges=std::make_shared<Impl::Tree>();
    // Borrow from the immutable input only during this scan. First-seen
    // order and the full owned face metadata stay in the published index.
    std::unordered_set<FaceIdentity,IdentityHash> identities;
    const kernel::FaceReference* previous_face{};
    for(const auto& face:mesh.triangle_references) {
        if(previous_face==&face)continue;
        if(kernel::figure::display_only(face.semantic_key))continue;
        if(!previous_face||previous_face->owner_id!=face.owner_id||previous_face->semantic_key!=face.semantic_key||
                previous_face->instance_path!=face.instance_path)
            if(identities.emplace(face.owner_id,face.semantic_key,face.instance_path).second)data->faces.push_back(face);
        previous_face=&face;
    }
    auto groups=std::make_shared<Impl::TriangleGroups>();
    groups->boxes.resize(mesh.triangles.size()/3);
    // Small/medium scenes favor tight face regions. Large scenes amortize
    // preparation with bounded regions inside each occurrence. Hysteresis
    // keeps ordinary append/removal near a threshold from repartitioning the
    // complete retained index. Exact geometry and selection are unchanged.
    const auto triangle_count=mesh.triangles.size()/3;
    bool occurrence_regions=triangle_count>131072;
    if(previous&&previous->impl_)
        occurrence_regions=previous->impl_->occurrence_regions?triangle_count>=65536:triangle_count>262144;
    if(const auto* value=std::getenv("ZIMA_VERIFY_PICKING_OCCURRENCE_REGIONS"))
        occurrence_regions=std::string_view(value)!="0";
    data->occurrence_regions=occurrence_regions;
    std::size_t triangles_per_region=occurrence_regions?256:64;
    // Verification-only policy sweep; the ordinary application uses the
    // measured default. All policies retain the same exact second-stage test.
    if(const auto* value=std::getenv("ZIMA_VERIFY_PICKING_REGION_LIMIT")) {
        std::size_t requested{};const std::string_view text{value};
        const auto parsed=std::from_chars(text.data(),text.data()+text.size(),requested);
        if(parsed.ec==std::errc{}&&parsed.ptr==text.data()+text.size()&&requested>0)triangles_per_region=requested;
    }
    const auto same_face=[&](std::size_t a,std::size_t b) {
        if(a>=mesh.triangle_references.size()||b>=mesh.triangle_references.size())return false;
        const auto& left=mesh.triangle_references[a];const auto& right=mesh.triangle_references[b];
        return left.instance_path==right.instance_path&&
            (occurrence_regions||(left.owner_id==right.owner_id&&left.semantic_key==right.semantic_key));
    };
    triangles->items.reserve(data->faces.size()+mesh.triangles.size()/3/triangles_per_region);
    edges->items.reserve(mesh.edges.size());
    for(std::size_t i=0;i*3+2<mesh.triangles.size();++i) {
        if(i>=dynamic_triangle_begin){data->triangle_uncullable.push_back(i);continue;}
        Impl::Box box;bool valid=true;
        for(int j=0;j<3;++j){const auto v=mesh.triangles[i*3+j];if(v>=mesh.vertices.size()){valid=false;break;}box.add(mesh.vertices[v]);}
        groups->boxes[i]=box;
        if(valid&&box.finite()) {
            if(!groups->ranges.empty()&&groups->ranges.back().second==i&&
                    i-groups->ranges.back().first<triangles_per_region&&same_face(groups->ranges.back().first,i)) {
                groups->ranges.back().second=i+1;triangles->items.back().box.add(box);
            } else {
                triangles->items.push_back({box,groups->ranges.size()});groups->ranges.emplace_back(i,i+1);
            }
        } else data->triangle_uncullable.push_back(i);
    }
    groups->fine.resize(groups->ranges.size());
    data->triangle_groups=std::move(groups);
    if(std::getenv("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,
        "Viewer picking regions=%zu triangles=%zu policy=%s limit=%zu\n",triangles->items.size(),mesh.triangles.size()/3,
        occurrence_regions?"occurrence":"face",triangles_per_region);
    for(std::size_t i=0;i<mesh.edges.size();++i) {
        if(i>=dynamic_edge_begin){data->edge_uncullable.push_back(i);continue;}
        Impl::Box box;for(const auto& p:mesh.edges[i].points)box.add(p);
        if(!mesh.edges[i].infinite&&box.finite())edges->items.push_back({box,i});else data->edge_uncullable.push_back(i);
    }
    const auto prepare=[&](auto next,const Impl::Trees* old) ->Impl::Trees {
        Impl::Trees result;
        if(old&&old->base->matches(*next)) {
            result.base=old->base;result.limit=next->items.size();return result;
        }
        if(old&&old->base->unchanged_prefix_of(*next)) {
            result.base=old->base;result.split=old->base->items.size();
            std::vector<Impl::Item> supplement(next->items.begin()+result.split,next->items.end());
            next->items=std::move(supplement);
            if(std::getenv("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,
                "Viewer picking tree retained items=%zu supplement=%zu\n",result.split,next->items.size());
            if(old->tail&&old->tail->matches(*next,result.split)) {
                result.tail=old->tail;result.limit=result.split+next->items.size();return result;
            }
        }
        if(!next->items.empty()) {
            next->nodes.reserve(next->items.size()/4+1);
            next->build(0,next->items.size());++data->tree_build_count;
        }
        if(result.base)result.tail=std::move(next);else result.base=std::move(next);
        return result;
    };
    data->triangles=prepare(std::move(triangles),previous&&previous->impl_?&previous->impl_->triangles:nullptr);
    data->edges=prepare(std::move(edges),previous&&previous->impl_?&previous->impl_->edges:nullptr);
    impl_=std::move(data);
}
std::vector<std::size_t> PickingIndex::triangles(const Vec3& o,const Vec3& d) const {
    const bool finite=std::isfinite(o.x)&&std::isfinite(o.y)&&std::isfinite(o.z)&&
        std::isfinite(d.x)&&std::isfinite(d.y)&&std::isfinite(d.z);
    auto result=impl_->triangle_uncullable;
    for(const auto region:impl_->triangles.query(o,d,0,{})) {
        const auto [begin,end]=impl_->triangle_groups->ranges[region];
        for(auto triangle=begin;triangle<end;++triangle)
            if(!finite||impl_->triangle_groups->boxes[triangle].hit(o,d,0))result.push_back(triangle);
    }
    // Preserve native scan order, including invalid/dynamic uncullable items.
    std::sort(result.begin(),result.end());return result;
}
std::vector<std::size_t> PickingIndex::edges(const Vec3& o,const Vec3& d,double tolerance) const {return impl_->edges.query(o,d,tolerance,impl_->edge_uncullable);}
std::vector<std::pair<std::size_t,std::size_t>> PickingIndex::point_ranges(
        const Vec3& o,const Vec3& d,double tolerance,std::size_t count) const {
    std::vector<std::pair<std::size_t,std::size_t>> ranges;
    const auto end=std::min(count,impl_->point_count);
    for(std::size_t i=0;i<end;i+=Impl::point_block) {
        const auto& box=impl_->point_bounds[i/Impl::point_block];
        if(box.finite()&&!box.hit(o,d,tolerance))continue;
        const auto until=std::min(end,i+Impl::point_block);
        if(!ranges.empty()&&ranges.back().second==i)ranges.back().second=until;
        else ranges.emplace_back(i,until);
    }
    if(end<count)ranges.emplace_back(end,count);
    return ranges;
}
void PickingIndex::visit_triangles(const Vec3& o,const Vec3& d,double& maximum,
        const std::function<void(std::size_t)>& visitor) const {
    for(const auto triangle:impl_->triangle_uncullable)visitor(triangle);
    const auto region=[&](std::size_t index) {
        const auto [begin,end]=impl_->triangle_groups->ranges[index];
        if(end-begin>16) {
            // Repeated visibility rays must not rescan all 256 triangle boxes
            // in a coarse occurrence region. Refine only visited regions and
            // retain the immutable subtree with this exact geometry packet.
            impl_->triangle_groups->fine_tree(index).visit(o,d,maximum,end,visitor);
            return;
        }
        for(auto triangle=begin;triangle<end&&maximum>=0;++triangle) {
            const auto at=impl_->triangle_groups->boxes[triangle].entry(o,d,0);
            if(std::isfinite(at)&&at<=maximum)visitor(triangle);
        }
    };
    impl_->triangles.base->visit(o,d,maximum,std::min(impl_->triangles.split,impl_->triangles.limit),region);
    if(impl_->triangles.tail)impl_->triangles.tail->visit(o,d,maximum,impl_->triangles.limit,region);
}
const std::vector<kernel::FaceReference>& PickingIndex::faces() const {return impl_->faces;}
std::size_t PickingIndex::spatial_tree_build_count() const {return impl_->tree_build_count;}
PickingIndex PickingIndex::with_appended_edges(std::size_t count) const {
    if(count>std::numeric_limits<std::size_t>::max()-impl_->edge_count)
        throw std::length_error("Picking annotation tail is too large");
    auto next=std::make_shared<Impl>(*impl_);
    next->tree_build_count=0;
    next->edge_uncullable.reserve(next->edge_uncullable.size()+count);
    for(std::size_t i=0;i<count;++i)next->edge_uncullable.push_back(next->edge_count+i);
    next->edge_count+=count;
    auto result=*this;result.impl_=std::move(next);return result;
}

std::vector<std::string> edge_treatment_boundary_owners(const kernel::ViewerEdge& edge) {
    std::set<std::string> owners(edge.edge_treatment_owner_ids.begin(),edge.edge_treatment_owner_ids.end());
    std::map<std::string,std::size_t> side_counts;
    for(const auto& side:edge.edge_treatment_side_references) {
        // Most sides are ordinary authored faces. Decoding the optional
        // ancestry first avoids copying two strings for every unrelated side.
        if(auto parent=kernel::boolean_face_parent(side.semantic_key)) {
            auto owner=std::move(parent->first),key=std::move(parent->second);
            while(auto ancestor=kernel::boolean_face_parent(key)) {
                owner=std::move(ancestor->first);key=std::move(ancestor->second);
            }
            if(key.starts_with("fillet:face")||key.starts_with("chamfer:face"))++side_counts[owner];
        }else if(side.semantic_key.starts_with("fillet:face")||side.semantic_key.starts_with("chamfer:face"))
            ++side_counts[side.owner_id];
    }
    for(const auto& [owner,count]:side_counts)if(count==1)owners.insert(owner);
    return {owners.begin(),owners.end()};
}

static std::vector<PickCandidate> ray_hits(
    const zima::kernel::ViewerMesh& mesh,
    const Vec3& ray_origin,
    const Vec3& ray_direction,
    bool include_occurrence_surfaces, const PickingIndex* index,std::string_view occurrence_prefix,
    bool include_figures) {
    std::vector<PickCandidate> candidates;
    std::vector<std::size_t> candidate_slots;
    if(index)candidate_slots=index->triangles(ray_origin,ray_direction);
    const auto count=index?candidate_slots.size():mesh.triangles.size()/3;
    for (std::size_t slot = 0; slot < count; ++slot) {
        const auto triangle=index?candidate_slots[slot]:slot;
        if (triangle >= mesh.triangle_references.size() ||
            (!include_figures && kernel::figure::display_only(mesh.triangle_references[triangle].semantic_key)) ||
            (!mesh.triangle_references[triangle].valid() &&
             !(include_occurrence_surfaces &&
               (!mesh.triangle_references[triangle].instance_path.empty()||!occurrence_prefix.empty()||
                mesh.triangle_references[triangle].owner_id.starts_with("assembly-weld:"))))) continue;
        if (const auto distance=triangle_hit(mesh,triangle,ray_origin,ray_direction)) {
            auto reference=mesh.triangle_references[triangle];
            if(!occurrence_prefix.empty())reference.instance_path=occurrence_prefix+reference.instance_path;
            candidates.push_back({triangle, *distance,std::move(reference)});
        }
    }
    std::stable_sort(candidates.begin(), candidates.end(),
        [](const PickCandidate& left, const PickCandidate& right) {
            return left.distance < right.distance;
        });
    std::vector<PickCandidate> unique_faces;
    unique_faces.reserve(candidates.size());
    for (const auto& candidate : candidates) {
        if (std::none_of(unique_faces.begin(), unique_faces.end(),
                [&](const PickCandidate& existing) {
                    return existing.reference == candidate.reference;
                })) {
            unique_faces.push_back(candidate);
        }
    }
    return unique_faces;
}

std::optional<double> visible_surface_depth(const kernel::ViewerMesh& mesh,
        const Vec3& origin,const Vec3& direction,const PickingIndex* index,
        const ReferencePickQuery& query) {
    const auto hits=visible_surface_candidates(mesh,origin,direction,index,query);
    if(hits.empty())return {};
    return hits.front().distance;
}

std::vector<PickCandidate> ordered_ray_candidates(
    const kernel::ViewerMesh& mesh, const Vec3& origin, const Vec3& direction,
    bool include_occurrence_surfaces, const PickingIndex* index, std::string_view occurrence_prefix) {
    return ray_hits(mesh,origin,direction,include_occurrence_surfaces,index,occurrence_prefix,false);
}

std::vector<ViewerCandidate> inspected_face_candidates(
    const kernel::ViewerMesh& mesh,const std::set<EdgeKey>& references,
    const std::vector<ViewerCandidate>& confirmed_faces) {
    // Confirmation only chooses a fragment of a requested reference. Without
    // references there is nothing to inspect, even if an old choice remains.
    // Avoid visiting every displayed/original triangle on ordinary tab return.
    if(references.empty())return {};
    const auto identity=[](const auto& face) {return EdgeKey{face.owner_id,face.semantic_key,face.instance_path};};
    using IdentityView=std::tuple<std::string_view,std::string_view,std::string_view>;
    const auto identity_view=[](const auto& face) {
        return IdentityView{face.owner_id,face.semantic_key,face.instance_path};
    };
    // Borrow the few requested identities. Copying three strings for every
    // triangle twice made an Origin-plane inspection scale with all text in
    // a large Assembly, even when none of its material faces was requested.
    std::map<IdentityView,const EdgeKey*> requested_faces;
    std::set<std::string_view> requested_paths;
    for(const auto& reference:references) {
        requested_faces.emplace(identity_view(reference),&reference);
        requested_paths.insert(reference.instance_path);
    }
    const auto source_identity=[&](const auto& face) {
        auto key=identity(face);
        while(const auto parent=kernel::boolean_face_parent(key.semantic_key)) {
            key.owner_id=parent->first;key.semantic_key=parent->second;
        }
        return key;
    };
    // A confirmed fragment is valid only while that exact occurrence is
    // still displayed. Check it once, not once for every matching triangle.
    std::map<EdgeKey,EdgeKey> confirmed_choices;
    for(const auto& candidate:confirmed_faces)
        if(std::ranges::any_of(mesh.triangle_references,[&](const auto& current) {
            return identity_view(current)==identity_view(candidate);
        }))confirmed_choices.try_emplace(source_identity(candidate),identity(candidate));
    std::vector<ViewerCandidate> result;
    std::set<EdgeKey> found;
    std::set<const EdgeKey*> displayed_sources;
    const auto append=[&](const auto& geometry,CandidateGeometry kind) {
        for(std::size_t i=0;i<geometry.triangle_references.size();++i) {
            const auto& face=geometry.triangle_references[i];
            if(i*3+2>=geometry.triangles.size()||face.semantic_key=="plane"||
                face.semantic_key.starts_with("origin:plane:"))continue;
            if(!requested_paths.contains(face.instance_path))continue;
            auto requested_entry=requested_faces.find(identity_view(face));
            if(requested_entry==requested_faces.end()) {
                // Native faces have no ancestry to decode. Boolean fragments
                // retain the same ultimate authored parent lookup as before.
                if(!face.semantic_key.starts_with("boolean:"))continue;
                const auto source=source_identity(face);
                requested_entry=requested_faces.find(identity_view(source));
                if(requested_entry==requested_faces.end())continue;
            }
            const auto* requested=requested_entry->second;
            if(kind==CandidateGeometry::OriginalReference&&displayed_sources.contains(requested))continue;
            const auto key=identity(face);
            if(kind==CandidateGeometry::Display) {
                displayed_sources.insert(requested);
                // An in-session click keeps the exact fragment. Reopening
                // inspection uses all currently visible descendants of the source.
                const auto choice=confirmed_choices.find(*requested);
                if(choice!=confirmed_choices.end()&&choice->second!=key)continue;
            }
            if(!found.insert(key).second)continue;
            result.push_back({CandidateKind::Face,0,i,face.owner_id,face.semantic_key,face.instance_path,kind});
        }
    };
    append(mesh,CandidateGeometry::Display);
    append(mesh.original_references,CandidateGeometry::OriginalReference);
    return result;
}

std::size_t next_candidate_index(
    std::size_t current, std::size_t candidate_count) {
    return candidate_count == 0 ? 0 : (current + 1) % candidate_count;
}

bool candidate_recolors_wire_edge(
    const ViewerCandidate& candidate,
    const zima::kernel::ViewerEdge& edge) {
    std::string source_key;
    const bool centerline=kernel::solid_state_source_key(edge.reference.semantic_key,source_key).starts_with("centerline:from:");
    if (candidate.kind == CandidateKind::Container &&
        (candidate.semantic_key.empty() || candidate.semantic_key == "solid") &&
        centerline) {
        return (edge.reference.owner_id == candidate.owner_id || edge.display_owner_id == candidate.owner_id) &&
            edge.reference.instance_path == candidate.instance_path;
    }
    const auto native_sketch_geometry = [&] {
        const auto& key = edge.reference.semantic_key;
        return key.starts_with("segment:") || key.starts_with("trim_piece:") ||
            key.starts_with("circle:") || key.starts_with("arc:") ||
            key.starts_with("corner_radius:") || key.starts_with("ellipse:") ||
            key.starts_with("elliptical_arc:") || key.starts_with("bspline:") ||
            key.starts_with("text:");
    };
    if (candidate.kind == CandidateKind::Occurrence) {
        if (!edge.reference.instance_path.starts_with(candidate.instance_path)) return false;
        // A visible Sketch is published as an overlay owned by this occurrence.
        // Leave datum frames, reference projections and other overlays alone.
        if (edge.overlay) return !edge.reference.instance_path.empty() && native_sketch_geometry();
        return !edge.construction && (!edge.reference.valid() || !edge.display_owner_id.empty());
    }
    if (candidate.kind == CandidateKind::Container &&
        (candidate.semantic_key.empty() || candidate.semantic_key == "solid")) {
        const bool screen_curve = edge.overlay &&
            (is_curve3d_edge(edge.reference.semantic_key)||edge.reference.semantic_key.starts_with("intersection:curve:from:")||
                edge.reference.semantic_key.starts_with("projection:curve:")||edge.reference.semantic_key.starts_with("wrap:sketch:")||edge.reference.semantic_key.starts_with("fem:mark:")||
                edge.reference.semantic_key.starts_with("fem:region:")||
                edge.reference.semantic_key.starts_with("render:marker:"));
        const auto& key = edge.reference.semantic_key;
        const bool inactive_sketch_profile = edge.overlay &&
            (key.starts_with("segment:") || key.starts_with("circle:") ||
             key.starts_with("arc:") || key.starts_with("corner_radius:") ||
             key.starts_with("ellipse:") ||
             key.starts_with("elliptical_arc:") ||
             key.starts_with("bspline:") || key.starts_with("text:"));
        const bool owns_boundary=feature_owns_display_edge(edge,candidate.owner_id,candidate.instance_path);
        return (!edge.construction || (inactive_sketch_profile && edge.dash_dot)) &&
            (!edge.overlay || screen_curve || inactive_sketch_profile) &&
            owns_boundary &&
            edge.reference.instance_path == candidate.instance_path;
    }
    if (candidate.kind == CandidateKind::Container &&
        candidate.semantic_key == "sketch") {
        return native_sketch_geometry() &&
            edge.reference.owner_id == candidate.owner_id &&
            edge.reference.instance_path == candidate.instance_path;
    }
    const bool exact_edge_candidate =
        (candidate.kind == CandidateKind::Axis && centerline) ||
        candidate.kind == CandidateKind::Edge ||
        candidate.kind == CandidateKind::TemplateRegion ||
        candidate.kind == CandidateKind::TemplateImage ||
        candidate.kind == CandidateKind::Symbol ||
        candidate.kind == CandidateKind::SketchSegment ||
        candidate.kind == CandidateKind::SketchCurve ||
        candidate.kind == CandidateKind::SketchTrimPiece ||
        candidate.kind == CandidateKind::SketchText ||
        candidate.kind == CandidateKind::SketchExternalReference;
    return exact_edge_candidate &&
        candidate.owner_id == edge.reference.owner_id &&
        candidate.semantic_key == edge.reference.semantic_key &&
        candidate.instance_path == edge.reference.instance_path;
}

bool candidate_uses_original_container_wire_edge(
    const ViewerCandidate& candidate,
    const zima::kernel::ViewerEdge& edge) {
    if(candidate.semantic_key=="container:display"||zima::kernel::smooth_transition_junction(edge))return false;
    // Boolean result fragments are retained for operational topology picks,
    // not as the authored solid/tool wire of the cutting/adding container.
    std::string source_key;
    if(kernel::solid_state_source_key(edge.reference.semantic_key,source_key).starts_with("boolean:"))return false;
    return candidate.kind == CandidateKind::Container &&
        (candidate.semantic_key.empty() || candidate.semantic_key == "solid") &&
        !edge.construction && !edge.overlay && !edge.parameter_seam && edge.reference.valid() &&
        !edge.reference.semantic_key.starts_with("step:edge:") &&
        !edge.reference.semantic_key.starts_with("iges:edge:") &&
        edge.reference.owner_id == candidate.owner_id &&
        edge.reference.instance_path == candidate.instance_path;
}

bool candidate_uses_face_boundary_overlay(
    const ViewerCandidate& candidate) {
    return candidate.kind == CandidateKind::Face;
}

std::vector<EdgePickCandidate> ordered_edge_candidates(
    const zima::kernel::ViewerMesh& mesh,
    const Vec3& ray_origin,
    const Vec3& ray_direction,
    double world_tolerance, const PickingIndex* index,
    const std::function<bool(const kernel::ViewerEdge&)>& edge_visible,
    const std::function<bool(const kernel::Vec3&)>& point_visible) {
    std::vector<EdgePickCandidate> candidates;
    const double ray_length_squared = dot(ray_direction, ray_direction);
    if (ray_length_squared <= 1.0e-18 || world_tolerance < 0.0) return candidates;
    std::vector<std::size_t> candidate_slots;
    if(index)candidate_slots=index->edges(ray_origin,ray_direction,world_tolerance);
    const auto count=index?candidate_slots.size():mesh.edges.size();
    for (std::size_t slot = 0; slot < count; ++slot) {
        const auto edge_index=index?candidate_slots[slot]:slot;
        const auto& edge = mesh.edges[edge_index];
        if(edge_visible&&!edge_visible(edge))continue;
        if (edge.reference.semantic_key.starts_with("placement-evaluated:")) continue;
        const bool cosmetic_thread = !edge.display_owner_id.empty() &&
            (edge.reference.semantic_key.starts_with("thread:wire:") ||
             edge.reference.semantic_key.starts_with(
                 "hole:cosmetic-thread:"));
        if ((!edge.reference.valid() && !cosmetic_thread && !edge.reference.owner_id.starts_with("assembly-weld:")) ||
            edge.points.size() < 2) continue;
        double nearest_ray_distance = std::numeric_limits<double>::max();
        bool hit = false;
        // The same candidate list offers a raster through its complete rectangular area.
        if(edge.reference.semantic_key.starts_with("template_image:") && edge.points.size()==5) {
            const auto a=edge.points[0],u=subtract(edge.points[1],a),v=subtract(edge.points[3],a);
            const auto normal=cross(u,v);const double denominator=dot(ray_direction,normal);
            if(std::abs(denominator)>1e-18) {
                const double t=dot(subtract(a,ray_origin),normal)/denominator;
                const auto p=subtract(add_scaled(ray_origin,ray_direction,t),a);
                const double du=dot(p,u),dv=dot(p,v);
                if(t>=0 && du>=0 && du<=dot(u,u) && dv>=0 && dv<=dot(v,v)) {hit=true;nearest_ray_distance=t;}
            }
        }
        for (std::size_t segment = 1; segment < edge.points.size(); ++segment) {
            const Vec3& p0 = edge.points[segment - 1];
            const Vec3 segment_direction = subtract(edge.points[segment], p0);
            const double segment_length_squared = dot(segment_direction, segment_direction);
            if (segment_length_squared <= 1.0e-18) continue;
            const Vec3 origin_delta = subtract(p0, ray_origin);
            const double b = dot(segment_direction, ray_direction);
            const double d = dot(segment_direction, origin_delta);
            const double e = dot(ray_direction, origin_delta);
            const double denominator =
                segment_length_squared * ray_length_squared - b * b;
            double segment_parameter = denominator > 1.0e-18
                ? (b * e - ray_length_squared * d) / denominator : 0.0;
            if (!edge.infinite) {
                segment_parameter = std::clamp(segment_parameter, 0.0, 1.0);
            }
            const Vec3 segment_point = add_scaled(p0, segment_direction, segment_parameter);
            double ray_parameter = dot(subtract(segment_point, ray_origin), ray_direction) /
                ray_length_squared;
            ray_parameter = std::max(ray_parameter, 0.0);
            const Vec3 ray_point = add_scaled(ray_origin, ray_direction, ray_parameter);
            if (length(subtract(segment_point, ray_point)) <= world_tolerance) {
                if(point_visible&&!edge.overlay&&!point_visible(segment_point))continue;
                hit = true;
                nearest_ray_distance = std::min(nearest_ray_distance, ray_parameter);
            }
        }
        if (hit) {
            auto reference = edge.reference;
            if (!reference.valid() && cosmetic_thread) {
                reference.owner_id = edge.display_owner_id;
                reference.semantic_key = "display-wire";
            }
            candidates.push_back(
                {edge_index, nearest_ray_distance, std::move(reference)});
        }
    }
    std::stable_sort(candidates.begin(), candidates.end(),
        [](const auto& left, const auto& right) { return left.distance < right.distance; });
    return candidates;
}

static std::vector<VertexPickCandidate> ordered_vertex_candidates_impl(
    const zima::kernel::ViewerMesh& mesh,
    const Vec3& ray_origin,
    const Vec3& ray_direction,
    double world_tolerance, const std::function<bool(const kernel::Vec3&)>& point_visible,
    const std::function<bool(const kernel::ViewerPoint&)>& point_allowed,
    bool placement_axes=false,const PickingIndex* point_index=nullptr) {
    std::vector<VertexPickCandidate> candidates;
    const double ray_length_squared = dot(ray_direction, ray_direction);
    if (ray_length_squared <= 1.0e-18 || world_tolerance < 0.0) return candidates;
    const auto scan=[&](std::size_t first,std::size_t end) {
        for (std::size_t index = first; index < end; ++index) {
            const auto& point = mesh.points[index];
            const double ray_parameter =
                dot(subtract(point.position, ray_origin), ray_direction) / ray_length_squared;
            if (ray_parameter < 0.0) continue;
            const Vec3 ray_point = add_scaled(ray_origin, ray_direction, ray_parameter);
            if (length(subtract(point.position, ray_point)) <= world_tolerance) {
                if(point_allowed&&!point_allowed(point))continue;
                if (!point.reference.valid()||point.reference.semantic_key.starts_with("projection:display-point:")) continue;
                if(point_visible&&!point.always_visible&&
                        !(placement_axes&&!kernel::axis_endpoint_parent_key(point.reference.semantic_key).empty())&&
                        !point_visible(point.position))continue;
                candidates.push_back({index, ray_parameter, point.reference});
            }
        }
    };
    if(point_index&&mesh.points.size()>=256) {
        for(const auto& [first,end]:point_index->point_ranges(ray_origin,ray_direction,world_tolerance,mesh.points.size()))
            scan(first,end);
    } else scan(0,mesh.points.size());
    std::stable_sort(candidates.begin(), candidates.end(),
        [](const auto& left, const auto& right) { return left.distance < right.distance; });
    return candidates;
}

std::vector<VertexPickCandidate> ordered_vertex_candidates(
        const kernel::ViewerMesh& mesh,const Vec3& origin,const Vec3& direction,double tolerance,
        const std::function<bool(const Vec3&)>& point_visible) {
    return ordered_vertex_candidates_impl(mesh,origin,direction,tolerance,point_visible,{});
}

std::vector<AxisPickCandidate> ordered_axis_candidates(
    const zima::kernel::ViewerMesh& mesh,
    const Vec3& ray_origin,
    const Vec3& ray_direction,
    double world_tolerance) {
    std::vector<AxisPickCandidate> candidates;
    const double ray_length_squared = dot(ray_direction, ray_direction);
    if (ray_length_squared <= 1.0e-18 || world_tolerance < 0.0) return candidates;
    for (std::size_t index = 0; index < mesh.axes.size(); ++index) {
        const auto& axis = mesh.axes[index];
        if (!axis.reference.valid() || axis.display_length <= 0.0) continue;
        const Vec3 segment_direction{
            axis.direction.x * axis.display_length,
            axis.direction.y * axis.display_length,
            axis.direction.z * axis.display_length};
        const Vec3 start{
            axis.point.x - segment_direction.x * 0.5,
            axis.point.y - segment_direction.y * 0.5,
            axis.point.z - segment_direction.z * 0.5};
        const double segment_length_squared = dot(segment_direction, segment_direction);
        const Vec3 origin_delta = subtract(start, ray_origin);
        const double b = dot(segment_direction, ray_direction);
        const double d = dot(segment_direction, origin_delta);
        const double e = dot(ray_direction, origin_delta);
        const double denominator =
            segment_length_squared * ray_length_squared - b * b;
        double segment_parameter = denominator > 1.0e-18
            ? (b * e - ray_length_squared * d) / denominator : 0.5;
        const bool infinite_sketch_axis =
            axis.reference.semantic_key == "sketch_axis:x" ||
            axis.reference.semantic_key == "sketch_axis:y";
        if (!infinite_sketch_axis) {
            segment_parameter = std::clamp(segment_parameter, 0.0, 1.0);
        }
        const Vec3 segment_point = add_scaled(start, segment_direction, segment_parameter);
        double ray_parameter = dot(subtract(segment_point, ray_origin), ray_direction) /
            ray_length_squared;
        ray_parameter = std::max(ray_parameter, 0.0);
        const Vec3 ray_point = add_scaled(ray_origin, ray_direction, ray_parameter);
        if (length(subtract(segment_point, ray_point)) <= world_tolerance) {
            candidates.push_back({index, ray_parameter, axis.reference});
        }
    }
    std::stable_sort(candidates.begin(), candidates.end(),
        [](const auto& left, const auto& right) { return left.distance < right.distance; });
    return candidates;
}

std::vector<DimensionPickCandidate> ordered_dimension_candidates(
    const zima::kernel::ViewerMesh& mesh,
    const Vec3& ray_origin,
    const Vec3& ray_direction,
    double world_tolerance) {
    zima::kernel::ViewerMesh lines;
    std::vector<std::size_t> dimension_indices;
    for (std::size_t index = 0; index < mesh.dimensions.size(); ++index) {
        const auto& dimension = mesh.dimensions[index];
        if (dimension.kind == zima::kernel::ViewerDimensionKind::Angular) {
            const Vec3 vertex = dimension.witness_first;
            const Vec3 radial = subtract(dimension.line_first, vertex);
            const double normal_length = length(dimension.plane_normal);
            if (length(radial) > 1.0e-12 && normal_length > 1.0e-12) {
                const Vec3 normal{
                    dimension.plane_normal.x / normal_length,
                    dimension.plane_normal.y / normal_length,
                    dimension.plane_normal.z / normal_length};
                constexpr int samples = 48;
                zima::kernel::ViewerEdge arc;
                arc.reference = dimension.reference;
                for (int sample = 0; sample <= samples; ++sample) {
                    const double angle = dimension.sweep_degrees *
                        3.14159265358979323846 / 180.0 * sample / samples;
                    const auto perpendicular = cross(normal, radial);
                    const double projection = dot(normal, radial);
                    arc.points.push_back({
                        vertex.x + radial.x * std::cos(angle) +
                            perpendicular.x * std::sin(angle) +
                            normal.x * projection * (1.0 - std::cos(angle)),
                        vertex.y + radial.y * std::cos(angle) +
                            perpendicular.y * std::sin(angle) +
                            normal.y * projection * (1.0 - std::cos(angle)),
                        vertex.z + radial.z * std::cos(angle) +
                            perpendicular.z * std::sin(angle) +
                            normal.z * projection * (1.0 - std::cos(angle))});
                }
                lines.edges.push_back(std::move(arc));
                dimension_indices.push_back(index);
                continue;
            }
        }
        lines.edges.push_back({
            {dimension.line_first, dimension.line_second}, dimension.reference});
        dimension_indices.push_back(index);
    }
    std::vector<DimensionPickCandidate> result;
    for (const auto& candidate : ordered_edge_candidates(
            lines, ray_origin, ray_direction, world_tolerance)) {
        if (candidate.edge >= dimension_indices.size()) continue;
        const auto dimension_index = dimension_indices[candidate.edge];
        if (std::none_of(result.begin(), result.end(), [&](const auto& existing) {
                return existing.dimension == dimension_index;
            })) {
            result.push_back(
                {dimension_index, candidate.distance, candidate.reference});
        }
    }
    return result;
}

int viewer_candidate_priority(const ViewerCandidate& candidate) {
        if (candidate.kind == CandidateKind::SketchExternalReference &&
            (candidate.semantic_key.starts_with("external_point:") ||
             candidate.semantic_key.starts_with("sketch_midpoint:") ||
             candidate.semantic_key.starts_with("sketch_intersection:") ||
             candidate.semantic_key.starts_with("sketch_curve_keypoint:"))) {
            return 0;
        }
        switch (candidate.kind) {
        case CandidateKind::TemplateRegion: return -1;
        case CandidateKind::SketchConstraint: return 0;
        case CandidateKind::Dimension: return 0;
        case CandidateKind::SketchTrimPiece: return 0;
        case CandidateKind::SketchExternalReference: return 1;
        case CandidateKind::Symbol:
        case CandidateKind::TemplateImage: return 3;
        case CandidateKind::SketchText: return 2;
        case CandidateKind::SketchCurve: return 2;
        // A real editable Sketch point owns an ordinary LMB gesture wherever
        // its marker overlaps annotations or reference geometry. Dimensions,
        // constraints and axes remain in this same ordered list for RMB
        // cycling, but may not prevent direct point dragging.
        case CandidateKind::SketchPoint: return -1;
        case CandidateKind::Vertex: return 0;
        case CandidateKind::Axis: return 1;
        // Authored Sketch geometry owns overlaps with the built-in axes.
        // Keep the axes available in the same list for explicit RMB cycling.
        case CandidateKind::SketchAxis: return 3;
        case CandidateKind::SketchSegment: return 2;
        case CandidateKind::Edge: return 2;
        case CandidateKind::Plane: return 3;
        case CandidateKind::Face: return 3;
        case CandidateKind::Container: return 4;
        case CandidateKind::Occurrence: return 5;
        }
        return 5;
    }

std::vector<ViewerCandidate> ordered_viewer_candidates(
    const zima::kernel::ViewerMesh& mesh,
    const Vec3& ray_origin,
    const Vec3& ray_direction,
    double world_tolerance) {
    zima::kernel::ViewerMesh references;
    references.vertices = mesh.original_references.vertices;
    references.triangles = mesh.original_references.triangles;
    references.triangle_references = mesh.original_references.triangle_references;
    references.edges = mesh.original_references.edges;
    references.points = mesh.original_references.points;
    references.axes = mesh.original_references.axes;
    return ordered_viewer_candidates(
        mesh, references, ray_origin, ray_direction, world_tolerance);
}

struct PickingMetadata::Impl {
    template<class Reference> static FaceIdentity identity(const Reference& ref) { return {ref.owner_id,ref.semantic_key,ref.instance_path}; }
    using StateOccurrence=std::pair<std::string,std::string>;
    // The string views below refer only to these immutable owned vectors, never
    // to the caller's packet (which may be retired asynchronously).
    const kernel::FaceReferenceArray display_faces,reference_faces;
    std::vector<std::size_t> thread_edges;
    std::set<std::pair<std::string,std::string>> visible_threads;
    std::array<std::vector<std::size_t>,2> external_origins;
    std::map<StateOccurrence,std::set<std::string>> current_state_owners;
    template<class Reference> static StateOccurrence state_source(const Reference& ref) {
        auto owner=ref.owner_id,key=ref.semantic_key;
        while(const auto parent=kernel::solid_state_parent(key)){owner=parent->first;key=parent->second;}
        return StateOccurrence{std::move(owner),ref.instance_path};
    }
    template<class Reference> bool obsolete_state_reference(const Reference& ref) const {
        const auto current=current_state_owners.find(state_source(ref));
        return current!=current_state_owners.end()&&!current->second.contains(ref.owner_id);
    }
    std::unordered_set<FaceIdentity,IdentityHash> persisted_identities;
    std::vector<kernel::VertexReference> display_point_references;
    std::vector<kernel::EdgeReference> display_edge_references;
    std::vector<kernel::AxisReference> display_axis_references;
    std::unordered_set<FaceIdentity,IdentityHash> displayed_points,displayed_edges,displayed_axes;
    std::unordered_set<std::string_view> displayed_source_paths;
    std::unordered_set<std::string> displayed_paths;
    bool has_local_display_faces{};
    bool has_persisted_source(const kernel::FaceReference& ref) const {
        if(persisted_identities.contains(identity(ref)))return true;
        if(!ref.semantic_key.starts_with("boolean:"))return false;
        auto source=ref;
        while(const auto parent=kernel::boolean_face_parent(source.semantic_key)) {
            source.owner_id=parent->first;source.semantic_key=parent->second;
        }
        return persisted_identities.contains(identity(source));
    }
    Impl(const kernel::ViewerMesh& mesh,const kernel::ViewerMesh& references,
            const PickingIndex* display_index,const PickingIndex* reference_index)
        :display_faces(display_index?display_index->faces():mesh.triangle_references),
         reference_faces(reference_index?reference_index->faces():references.triangle_references) {
        // Own the small identities, not another geometry packet. Membership
        // must not scan the complete scene for every nearby original support.
        display_axis_references.reserve(mesh.axes.size());
        // Only native Sketch membership uses these two indexes. Imported
        // topology needs no extra identity copy merely to offer its first face.
        for(const auto& point:mesh.points)if(point.reference.semantic_key.starts_with("point:"))
            display_point_references.push_back(point.reference);
        for(const auto& edge:mesh.edges) {
            const auto& key=edge.reference.semantic_key;
            if(key.starts_with("segment:")||key.starts_with("circle:")||key.starts_with("arc:")||
                    key.starts_with("ellipse:")||key.starts_with("elliptical_arc:")||key.starts_with("bspline:"))
                display_edge_references.push_back(edge.reference);
        }
        for(const auto& axis:mesh.axes)display_axis_references.push_back(axis.reference);
        displayed_points.reserve(display_point_references.size());
        displayed_edges.reserve(display_edge_references.size());
        displayed_axes.reserve(display_axis_references.size());
        for(const auto& ref:display_point_references)displayed_points.insert(identity(ref));
        for(const auto& ref:display_edge_references)displayed_edges.insert(identity(ref));
        for(const auto& ref:display_axis_references)displayed_axes.insert(identity(ref));
        for(const auto& face:display_faces) {
            displayed_paths.insert(face.instance_path);
            if(face.is_thread_surface())visible_threads.emplace(face.owner_id,face.instance_path);
        }
        for(const auto& edge:mesh.edges)displayed_paths.insert(edge.reference.instance_path);
        for(const auto& point:mesh.points)displayed_paths.insert(point.reference.instance_path);
        for(const auto& axis:mesh.axes)displayed_paths.insert(axis.reference.instance_path);
        for(std::size_t i=0;i<mesh.edges.size();++i)
            if(!mesh.edges[i].display_owner_id.empty()&&mesh.edges[i].reference.semantic_key.starts_with("thread:wire:"))
                thread_edges.push_back(i);
        const std::array packets{&mesh,&references};
        for(std::size_t packet=0;packet<packets.size();++packet)
            for(std::size_t i=0;i<packets[packet]->points.size();++i)
                if(packets[packet]->points[i].reference.semantic_key=="external_point:sketch_origin")
                    external_origins[packet].push_back(i);
        for(const auto& ref:display_faces)if(kernel::solid_state_parent(ref.semantic_key))
            current_state_owners[state_source(ref)].insert(ref.owner_id);
        for(const auto& ref:reference_faces)if(ref.valid())persisted_identities.insert(identity(ref));
        for(const auto& ref:display_faces) {
            if(!ref.instance_path.empty()&&ref.valid()&&has_persisted_source(ref))displayed_source_paths.insert(ref.instance_path);
            has_local_display_faces|=ref.valid()&&ref.instance_path.empty();
        }
    }
};

PickingMetadata::PickingMetadata(const kernel::ViewerMesh& mesh,const kernel::ViewerMesh& references,
        const PickingIndex* display_index,const PickingIndex* reference_index)
    :impl_(std::make_shared<const Impl>(mesh,references,display_index,reference_index)) {}

std::vector<ViewerCandidate> ordered_viewer_candidates(
    const zima::kernel::ViewerMesh& mesh,
    const zima::kernel::ViewerMesh& references,
    const Vec3& ray_origin,
    const Vec3& ray_direction,
    double world_tolerance, bool offer_result_faces, bool offer_original_containers, bool offer_original_faces,
    const PickingIndex* display_index, const PickingIndex* reference_index,
    const std::function<bool(const zima::kernel::ViewerEdge&)>& edge_visible,
    const PickingMetadata* metadata,const PickingMetadata* reference_visibility_context,
    const ReferencePickQuery* query,std::span<const ThreadPickBand> thread_bands) {
    std::vector<ViewerCandidate> result;
    if(query&&query->faces&&!query->edges&&!query->points&&!query->axes) {
        // A displayed face already carries its exact source identity. No
        // original support membership, owner grouping or point/edge metadata
        // is needed to offer it. This is also the first-hover placement path.
        for(const auto& hit:visible_surface_candidates(mesh,ray_origin,ray_direction,display_index,*query)) {
            const auto& ref=hit.reference;
            if(ref.valid()&&ref.semantic_key!="container:display"&&!kernel::figure::display_only(ref.semantic_key))
                result.push_back({CandidateKind::Face,hit.distance,hit.triangle,
                    ref.owner_id,ref.semantic_key,ref.instance_path,CandidateGeometry::Display});
        }
        return result;
    }
    static const bool profile=std::getenv("ZIMA_CPP_PICK_PHASES")!=nullptr;
    auto phase_at=profile?std::chrono::steady_clock::now():std::chrono::steady_clock::time_point{};
    std::size_t visibility_calls{},visibility_casts{};
    const auto phase=[&](const char* label,CandidateGeometry geometry) {
        if(!profile)return;
        const auto now=std::chrono::steady_clock::now();
        const auto ms=std::chrono::duration<double,std::milli>(now-phase_at).count();phase_at=now;
        if(ms>25.)std::fprintf(stderr,"Reference phase %s geometry=%d visible=%d count=%zu calls=%zu casts=%zu ms=%.3f\n",
            label,int(geometry),query!=nullptr,result.size(),visibility_calls,visibility_casts,ms);
    };
    std::optional<PickingMetadata> local_metadata;
    if(!metadata){local_metadata.emplace(mesh,references,display_index,reference_index);metadata=&*local_metadata;}
    const auto& data=*metadata->impl_;
    // A small reference suffix still belongs to the same displayed material.
    // Use that scene's visibility/ancestry rules without copying its geometry
    // or interpreting suffix-local point/edge indices as full-scene indices.
    const auto& context=reference_visibility_context?*reference_visibility_context->impl_:data;
    const auto obsolete_state_reference=[&](const auto& ref){return context.obsolete_state_reference(ref);};
    const auto has_persisted_source=[&](const auto& ref){return data.has_persisted_source(ref);};
    const auto& displayed_source_paths=context.displayed_source_paths;
    const bool has_local_display_faces=context.has_local_display_faces;
    const auto reference_path_visible=[&](const auto& reference) {
        return !query||reference.instance_path.empty()||context.displayed_paths.contains(reference.instance_path);
    };
    const auto persisted_face_hits = query?std::vector<PickCandidate>{}:ordered_ray_candidates(
        references, ray_origin, ray_direction, false, reference_index);
    std::map<std::array<double,6>,double> clear_depths;
    std::optional<OcclusionWitnesses> witnesses;
    if(query&&query->occlude)witnesses.emplace(query->occluders?*query->occluders:mesh,
        ray_origin,ray_direction,world_tolerance,query->perspective_eye);
    const auto remember_occluder=[&](std::size_t triangle) {
        if(witnesses)witnesses->remember(triangle);
    };
    // The viewer's separate wire depth prepass includes transparent material.
    // Face fill can transmit while a rear topology wire remains undrawn.
    const std::function<bool(const Vec3&)> point_visible=query&&query->occlude
        ? std::function<bool(const Vec3&)>{[&](const Vec3& point) {
            if(profile)++visibility_calls;
            auto origin=ray_origin,direction=ray_direction;
            if(query->perspective_eye) {
                origin=*query->perspective_eye;direction=subtract(point,origin);
                const double size=length(direction);if(size<=1.e-12)return true;
                direction={direction.x/size,direction.y/size,direction.z/size};
            } else {
                const double squared=dot(direction,direction);if(squared<=1.e-18)return true;
                const auto t=dot(subtract(point,origin),direction)/squared;
                origin=add_scaled(point,direction,-t);
            }
            const double distance=dot(subtract(point,origin),direction)/dot(direction,direction);
            // Only a raster/depth tie tolerance; never used to define a CAD support.
            const double tie=std::max(1.e-7,8.*std::numeric_limits<float>::epsilon()*
                std::max({1.,std::abs(point.x),std::abs(point.y),std::abs(point.z)}));
            const auto& occluders=query->occluders?*query->occluders:mesh;
            // A previously hit triangle is an exact occlusion witness for
            // nearby rays too. Test its trimmed display triangle, never its
            // infinite supporting plane. Misses still use the full BVH.
            if(witnesses->blocks(point,origin,direction,distance-tie))return false;
            const std::array key{origin.x,origin.y,origin.z,direction.x,direction.y,direction.z};
            const auto maximum=distance-tie;
            const auto entry=clear_depths.try_emplace(key,0.).first;
            if(entry->second>=maximum)return true;
            if(profile)++visibility_casts;
            if(const auto blocker=occluding_surface(occluders,origin,direction,
                    query->occluders?query->occluder_index:display_index,maximum)) {
                remember_occluder(*blocker);return false;
            }
            entry->second=maximum;
            return true;
        }}:std::function<bool(const Vec3&)>{};
    const auto wire_visible=[&](const kernel::ViewerEdge& edge) {
        return (!edge_visible||edge_visible(edge))&&
            (!query||query->material_edges||edge.overlay||edge.construction||is_curve3d_edge(edge.reference.semantic_key));
    };
    std::optional<std::pair<std::string,std::string>> visible_treatment;
    const ThreadPickBand* visible_thread=nullptr;
    const auto append_geometry = [&](const zima::kernel::ViewerMesh& source,
                                     CandidateGeometry geometry) {
        const bool axes_only=query&&query->display_prefix&&geometry==CandidateGeometry::OriginalReference;
        // Standalone Thread owns a visual cylindrical envelope but no B-Rep
        // face. Build a transient pick-only skin between its two displayed
        // rings so hovering anywhere on the apparent cylinder offers the
        // parent Container. This skin never enters ViewerMesh, persistence,
        // highlighting, or the reference candidate kinds.
        if (!query && geometry == CandidateGeometry::Display) {
            struct ThreadRings {
                const zima::kernel::ViewerEdge* start{};
                const zima::kernel::ViewerEdge* end{};
                std::size_t start_index{};
            };
            using ThreadOccurrence = std::pair<std::string, std::string>;
            std::map<ThreadOccurrence, ThreadRings> rings;
            for (const auto index : data.thread_edges) {
                const auto& edge = source.edges[index];
                if (edge.display_owner_id.empty() ||
                    !edge.reference.semantic_key.starts_with("thread:wire:")) {
                    continue;
                }
                auto& pair = rings[{edge.display_owner_id,
                    edge.reference.instance_path}];
                if (edge.reference.semantic_key.ends_with(":start")) {
                    pair.start = &edge;
                    pair.start_index = index;
                } else if (edge.reference.semantic_key.ends_with(":end")) {
                    pair.end = &edge;
                }
            }
            for (const auto& [occurrence, pair] : rings) {
                const auto& [owner, instance_path] = occurrence;
                if (pair.start == nullptr || pair.end == nullptr ||
                    pair.start->points.size() < 3 ||
                    pair.start->points.size() != pair.end->points.size()) {
                    continue;
                }
                zima::kernel::ViewerMesh skin;
                const std::size_t segment_count = pair.start->points.size() - 1;
                skin.vertices.reserve(segment_count * 2);
                for (std::size_t index = 0; index < segment_count; ++index) {
                    skin.vertices.push_back(pair.start->points[index]);
                    skin.vertices.push_back(pair.end->points[index]);
                }
                const zima::kernel::FaceReference pick_reference{
                    owner, "thread:picking-cylinder", instance_path};
                for (std::size_t index = 0; index < segment_count; ++index) {
                    const auto next = (index + 1) % segment_count;
                    const auto a = static_cast<std::uint32_t>(index * 2);
                    const auto b = static_cast<std::uint32_t>(next * 2);
                    skin.triangles.insert(skin.triangles.end(),
                        {a, b, a + 1, b, b + 1, a + 1});
                    skin.triangle_references.push_back(pick_reference);
                    skin.triangle_references.push_back(pick_reference);
                }
                const auto hits = ordered_ray_candidates(
                    skin, ray_origin, ray_direction);
                if (!hits.empty()) {
                    result.push_back({CandidateKind::Container,
                        hits.front().distance, pair.start_index, owner, {}, instance_path,
                        CandidateGeometry::Display});
                }
            }
        }
        const auto display_face_hits = geometry == CandidateGeometry::Display
            ? query ? (query->faces?visible_surface_candidates(source,ray_origin,ray_direction,display_index,*query):std::vector<PickCandidate>{})
                : ray_hits(source, ray_origin, ray_direction, true, display_index, {}, true)
            : std::vector<PickCandidate>{};
        if(!query&&!thread_bands.empty()&&!data.visible_threads.empty()) {
            const auto hit=std::ranges::find_if(display_face_hits,[](const auto& face) {
                const auto& key=face.reference.semantic_key;
                return !key.starts_with("thread:surface:")&&!key.starts_with("origin:")&&key!="plane"&&key!="plane:end";
            });
            if(hit!=display_face_hits.end()) {
                auto owner=hit->reference.owner_id,key=hit->reference.semantic_key;
                while(const auto parent=kernel::boolean_face_parent(key)){owner=parent->first;key=parent->second;}
                for(const auto& band:thread_bands) {
                    if(band.path!=hit->reference.instance_path||band.support_owner!=owner||band.support_key!=key||
                        !data.visible_threads.contains({band.owner,band.path}))continue;
                    // Resolve the analytic intersection on the same side as the visible
                    // fragment. A back-facing bore must use the far root of the ray.
                    const auto delta=subtract(ray_origin,band.origin);
                    const auto u=cross(delta,band.axis),v=cross(ray_direction,band.axis);
                    const double a=dot(v,v),b=dot(u,v),c=dot(u,u)-band.radius*band.radius;
                    const double disc=b*b-a*c;
                    if(a<1.e-18||disc<0.)continue;
                    const double t=(-b+std::copysign(std::sqrt(disc),a*hit->distance+b))/a;
                    if(t<0.)continue;
                    const auto p=add_scaled(ray_origin,ray_direction,t);
                    if(dot(subtract(p,band.origin),band.axis)<band.start-1.e-7||
                        dot(subtract(p,band.end),band.normal)>1.e-7)continue;
                    visible_thread=&band;
                    result.push_back({CandidateKind::Container,hit->distance,hit->triangle,band.owner,{},band.path,geometry});
                    break;
                }
            }
        }
        if(query&&(!query->occluders||query->occluders==&mesh))
            for(const auto& hit:display_face_hits)remember_occluder(hit.triangle);
        if(!display_face_hits.empty()) {
            const auto& reference=display_face_hits.front().reference;
            auto key=reference.semantic_key;
            while(const auto parent=kernel::boolean_face_parent(key))key=parent->second;
            if(key.starts_with("fillet:face")||key.starts_with("chamfer:face"))
                visible_treatment=std::pair{reference.display_owner_id.empty()?source_face_owner(reference):reference.display_owner_id,reference.instance_path};
        }
        const auto& faces = geometry == CandidateGeometry::Display
            ? display_face_hits : persisted_face_hits;
        // Weld presentation tags intentionally have no topology key. Only
        // offer the authored feature, never a face or edge for a CAD reference.
        const auto weld_hit=[&](const auto& ref,double distance,std::size_t index) {
            constexpr std::string_view prefix="assembly-weld:";
            if(!ref.semantic_key.empty()||!ref.owner_id.starts_with(prefix))return false;
            if(!query&&geometry==CandidateGeometry::Display) {
                const auto owner=ref.owner_id.substr(prefix.size());
                if(std::ranges::none_of(result,[&](const auto& item) {
                    return item.kind==CandidateKind::Container&&item.owner_id==owner&&item.instance_path==ref.instance_path;
                }))result.push_back({CandidateKind::Container,distance,index,owner,{},ref.instance_path,geometry});
            }
            return true;
        };
        for (const auto& face : faces) {
            if (kernel::figure::display_only(face.reference.semantic_key) &&
                (query || geometry!=CandidateGeometry::Display)) continue;
            if(geometry==CandidateGeometry::OriginalReference&&obsolete_state_reference(face.reference))continue;
            // In a Part, valid display-face identities are the persisted
            // source identities carried by the actually visible Body
            // fragments. The full untrimmed source faces remain stored for
            // dependency resolution, but must not become a second picker.
            if (!offer_original_faces && geometry == CandidateGeometry::OriginalReference &&
                has_local_display_faces && face.reference.instance_path.empty()) {
                if(offer_original_containers&&face.reference.valid()&&
                    face.reference.semantic_key!="plane"&&!face.reference.semantic_key.starts_with("origin:")&&
                    std::ranges::none_of(result,[&](const auto& item){return item.kind==CandidateKind::Container&&
                        item.owner_id==face.reference.owner_id&&item.instance_path==face.reference.instance_path;}))
                    result.push_back({CandidateKind::Container,face.distance,face.triangle,face.reference.owner_id,{},face.reference.instance_path,geometry});
                continue;
            }
            // A Plane's filled interior quad (built-in Origin XY/YZ/XZ, or a
            // user construction Plane's entity quad) is display/hit-test
            // geometry for its rectangular border only; the interior itself
            // must not be selectable -- see the matching border-edge
            // Face/Container generation below, which is the sole way a Plane
            // is now offered/selected.
            if (face.reference.semantic_key == "plane" || face.reference.semantic_key == "plane:end" ||
                face.reference.semantic_key.starts_with("origin:plane:")) continue;
            const bool origin_reference =
                face.reference.semantic_key.starts_with("origin:");
            const bool persisted_occurrence = geometry == CandidateGeometry::Display &&
                !face.reference.instance_path.empty() &&
                std::any_of(persisted_face_hits.begin(), persisted_face_hits.end(),
                    [&](const auto& persisted) {
                        return persisted.reference.instance_path ==
                            face.reference.instance_path;
                    });
            if (!query && !origin_reference && !face.reference.instance_path.empty() &&
                std::none_of(result.begin(), result.end(), [&](const ViewerCandidate& item) {
                    return item.kind == CandidateKind::Occurrence &&
                        item.instance_path == face.reference.instance_path;
                })) {
                result.push_back({CandidateKind::Occurrence, face.distance, face.triangle,
                                  {}, {}, face.reference.instance_path, geometry});
            }
            if(weld_hit(face.reference,face.distance,face.triangle))continue;
            // A mannequin has material tags for shading, but no selectable topology.
            // Keep the ordinary occurrence above for the Assembly, and the
            // single feature owner below when the Part itself is active.
            if (kernel::figure::display_only(face.reference.semantic_key)) {
                if (!face.reference.owner_id.empty() &&
                    std::ranges::none_of(result,[&](const auto& candidate) {
                        return candidate.kind==CandidateKind::Container &&
                            candidate.owner_id==face.reference.owner_id &&
                            candidate.instance_path==face.reference.instance_path;
                    }))
                    result.push_back({CandidateKind::Container,face.distance,face.triangle,
                        face.reference.owner_id,{},face.reference.instance_path,geometry});
                continue;
            }
            // A display triangle owns an occurrence even without a persisted
            // face identity. It must never become a topology/placement reference.
            if (!face.reference.valid()) continue;
            // An Assembly uses the same visible-fragment/source-identity
            // contract as Part. Match all three identity fields so repeated
            // occurrences never borrow another instance's original topology.
            const bool displayed_source = geometry == CandidateGeometry::Display &&
                has_persisted_source(face.reference);
            const bool hidden_source_face = !offer_original_faces && geometry == CandidateGeometry::OriginalReference &&
                displayed_source_paths.contains(face.reference.instance_path);
            if (!hidden_source_face && (!persisted_occurrence || offer_result_faces || displayed_source) &&
                face.reference.semantic_key != "container:display") {
                result.push_back({CandidateKind::Face, face.distance, face.triangle,
                                  face.reference.owner_id, face.reference.semantic_key,
                                  face.reference.instance_path, geometry});
            }
            if(query)continue;
            const bool persisted_container = persisted_occurrence && !displayed_source;
            constexpr std::string_view entity_suffix{":entity"};
            const bool datum_entity = face.reference.owner_id.ends_with(entity_suffix) &&
                face.reference.semantic_key == "plane";
            const bool transparent_sheet_state =
                face.reference.semantic_key.starts_with("sheet-state:from:");
            const std::string container_owner = datum_entity
                ? face.reference.owner_id.substr(0,
                    face.reference.owner_id.size() - entity_suffix.size())
                : !face.reference.display_owner_id.empty()
                    ? face.reference.display_owner_id
                    : transparent_sheet_state ? std::string{} : source_face_owner(face.reference);
            if (!container_owner.empty() && !origin_reference && !persisted_container &&
                (!hidden_source_face || offer_original_containers) &&
                std::none_of(result.begin(), result.end(), [&](const ViewerCandidate& item) {
                    return item.kind == CandidateKind::Container &&
                        item.owner_id == container_owner &&
                        item.instance_path == face.reference.instance_path;
                })) {
                result.push_back({CandidateKind::Container, face.distance, face.triangle,
                                  container_owner, datum_entity ? "plane" : face.reference.semantic_key=="container:display" ? "container:display" : "",
                                  face.reference.instance_path, geometry});
            }
        }
        const auto source_wire_visible=[&](const kernel::ViewerEdge& edge) {
            // Saved untrimmed material is for resolving exact references, not
            // a second visible wire. Current display edges carry the same CAD
            // identities; only explicit overlay/construction copies need the
            // original packet (including screen-constant plane borders).
            if(query&&geometry==CandidateGeometry::OriginalReference&&!reference_visibility_context&&
                    !edge.overlay&&!edge.construction)return false;
            return wire_visible(edge)&&(geometry==CandidateGeometry::Display||reference_path_visible(edge.reference));
        };
        phase("faces",geometry);
        if(!axes_only&&(!query||query->edges))for (const auto& edge : ordered_edge_candidates(
                source, ray_origin, ray_direction, world_tolerance,
                geometry==CandidateGeometry::Display?display_index:reference_index,source_wire_visible,point_visible)) {
            // Filter before creating both the exact edge and its owning
            // Container/occurrence offer. A hidden wire must not offer its
            // parent from an invisible position in otherwise empty space.
            if(edge_visible&&edge.edge<source.edges.size()&&!edge_visible(source.edges[edge.edge]))continue;
            if(geometry==CandidateGeometry::OriginalReference&&obsolete_state_reference(edge.reference))continue;
            if(weld_hit(edge.reference,edge.distance,edge.edge))continue;
            // Screen-sized render symbols are picked by MeshView against the
            // same projected strokes it paints, never their world-sized wire.
            if(edge.reference.semantic_key.starts_with("render:marker:"))continue;
            if (edge.edge < source.edges.size() &&
                source.edges[edge.edge].parameter_seam) continue;
            // Hidden sketch construction remains persisted for existing links,
            // but only its displayed copy may be offered for new selections.
            if (geometry == CandidateGeometry::OriginalReference &&
                edge.edge < source.edges.size() && source.edges[edge.edge].construction &&
                (edge.reference.semantic_key.starts_with("segment:") ||
                 edge.reference.semantic_key.starts_with("circle:") ||
                 edge.reference.semantic_key.starts_with("arc:") ||
                 edge.reference.semantic_key.starts_with("ellipse:") ||
                 edge.reference.semantic_key.starts_with("elliptical_arc:") ||
                 edge.reference.semantic_key.starts_with("bspline:")) &&
                !data.displayed_edges.contains(PickingMetadata::Impl::identity(edge.reference))) continue;
            if (edge.reference.semantic_key == "seam" ||
                edge.reference.semantic_key.starts_with("seam:")) {
                continue;
            }
            // Plane borders in the display packet are unscaled model-space
            // helpers. Their one visible/pickable screen-constant copy lives
            // in the rebuilt persisted-reference packet.
            if (geometry == CandidateGeometry::Display &&
                edge.edge < source.edges.size() && source.edges[edge.edge].overlay &&
                (edge.reference.semantic_key == "border" || edge.reference.semantic_key == "plane:end" ||
                 edge.reference.semantic_key.starts_with("origin:plane:"))) {
                continue;
            }
            if (edge.edge < source.edges.size() &&
                !source.edges[edge.edge].display_owner_id.empty() &&
                (source.edges[edge.edge].reference.semantic_key.starts_with(
                     "thread:wire:") ||
                 source.edges[edge.edge].reference.semantic_key.starts_with(
                     "hole:cosmetic-thread:") ||
                 source.edges[edge.edge].reference.semantic_key.starts_with("fem:mark:") ||
                 source.edges[edge.edge].reference.semantic_key.starts_with("fem:region:") ||
                 source.edges[edge.edge].reference.semantic_key.starts_with("render:marker:"))) {
                if(query)continue;
                const auto& display_edge = source.edges[edge.edge];
                // Screen-size glyphs are picked against the same projected
                // strokes used for painting by MeshView.
                if(fem_symbol(display_edge))continue;
                if (std::none_of(result.begin(), result.end(),
                        [&](const ViewerCandidate& item) {
                            return item.kind == CandidateKind::Container &&
                                item.owner_id == display_edge.display_owner_id &&
                                item.instance_path ==
                                    display_edge.reference.instance_path;
                        })) {
                    result.push_back({CandidateKind::Container, edge.distance,
                        edge.edge, display_edge.display_owner_id, {},
                        display_edge.reference.instance_path, geometry});
                }
                continue;
            }
            // A Plane is selected through its rectangular border only: the
            // 4 border segments (built-in Origin "origin:plane:<key>", or a
            // user construction Plane's "border") resolve to the same
            // Face/Container candidate pair the filled interior used to
            // produce, so every existing Plane-picking command (which
            // matches on CandidateKind::Face) and the ordinary whole-object
            // Container selection keep working -- only the pickable region
            // moved from the interior quad to its outline.
            if (edge.reference.semantic_key == "border" || edge.reference.semantic_key == "plane:end" ||
                edge.reference.semantic_key.starts_with("origin:plane:")) {
                constexpr std::string_view entity_suffix{":entity"};
                const bool datum_entity =
                    edge.reference.owner_id.ends_with(entity_suffix) &&
                    edge.reference.semantic_key == "border";
                result.push_back({CandidateKind::Plane, edge.distance, edge.edge,
                                  edge.reference.owner_id,
                                  edge.reference.semantic_key == "border"
                                      ? "plane" : edge.reference.semantic_key,
                                  edge.reference.instance_path, geometry});
                if(query)continue;
                const std::string container_owner = datum_entity
                    ? edge.reference.owner_id.substr(0,
                        edge.reference.owner_id.size() - entity_suffix.size())
                    : edge.reference.owner_id;
                if (std::none_of(result.begin(), result.end(),
                        [&](const ViewerCandidate& item) {
                            return item.kind == CandidateKind::Container &&
                                item.owner_id == container_owner &&
                                item.instance_path == edge.reference.instance_path;
                        })) {
                    result.push_back({CandidateKind::Container, edge.distance, edge.edge,
                                      container_owner, edge.reference.semantic_key == "border" ? "plane" : "",
                                      edge.reference.instance_path, geometry});
                }
                continue;
            }
            const auto kind = edge.reference.semantic_key.starts_with("symbol:")
                ? CandidateKind::Symbol
                : edge.reference.semantic_key.starts_with("repeat_region:")
                ? CandidateKind::TemplateRegion
                : edge.reference.semantic_key.starts_with("template_image:")
                ? CandidateKind::TemplateImage
                : edge.reference.semantic_key.starts_with("trim_piece:")
                ? CandidateKind::SketchTrimPiece
                : edge.reference.semantic_key.starts_with("external_edge:")
                  || edge.reference.semantic_key.starts_with("external_axis:")
                  || edge.reference.semantic_key.starts_with("external_face:")
                ? CandidateKind::SketchExternalReference
                : edge.reference.semantic_key.starts_with("text:")
                ? CandidateKind::SketchText
                : edge.reference.semantic_key.starts_with("segment:")
                ? CandidateKind::SketchSegment
                : edge.reference.semantic_key.starts_with("circle:") ||
                  edge.reference.semantic_key.starts_with("arc:") ||
                  edge.reference.semantic_key.starts_with("corner_radius:") ||
                  edge.reference.semantic_key.starts_with("ellipse:") ||
                  edge.reference.semantic_key.starts_with("elliptical_arc:") ||
                  edge.reference.semantic_key.starts_with("bspline:")
                    ? CandidateKind::SketchCurve : CandidateKind::Edge;
            if ((kind != CandidateKind::Symbol && kind != CandidateKind::SketchText &&
                 kind != CandidateKind::SketchExternalReference) ||
                std::none_of(result.begin(), result.end(), [&](const auto& candidate) {
                    return candidate.kind == kind &&
                        candidate.owner_id == edge.reference.owner_id &&
                        candidate.semantic_key == edge.reference.semantic_key &&
                        candidate.geometry == geometry;
                })) {
                result.push_back({kind, edge.distance, edge.edge,
                                  edge.reference.owner_id, edge.reference.semantic_key,
                                  edge.reference.instance_path, geometry});
            }
            if(query)continue;
            if ((is_curve3d_edge(edge.reference.semantic_key)||
                 (geometry==CandidateGeometry::Display&&(edge.reference.semantic_key.starts_with("intersection:curve:from:")||
                    edge.reference.semantic_key.starts_with("projection:curve:")||edge.reference.semantic_key.starts_with("wrap:sketch:")))) &&
                edge.edge < source.edges.size() &&
                !source.edges[edge.edge].display_owner_id.empty() &&
                std::none_of(result.begin(), result.end(),
                    [&](const ViewerCandidate& candidate) {
                        return candidate.kind == CandidateKind::Container &&
                            candidate.owner_id ==
                                source.edges[edge.edge].display_owner_id &&
                            candidate.instance_path ==
                                edge.reference.instance_path;
                    })) {
                // A 3D Curve may consist of many persisted segment entities,
                // but ordinary Part interaction offers their parent history
                // container exactly once. Edge-taking commands can still
                // consume the exact preceding Edge candidate.
                result.push_back({CandidateKind::Container, edge.distance,
                    edge.edge, source.edges[edge.edge].display_owner_id, {},
                    edge.reference.instance_path, geometry});
            }
            const bool native_sketch_geometry =
                kind == CandidateKind::SketchSegment ||
                kind == CandidateKind::SketchCurve ||
                kind == CandidateKind::SketchText;
            if (native_sketch_geometry &&
                std::none_of(result.begin(), result.end(),
                    [&](const ViewerCandidate& candidate) {
                        const auto& display_owner =
                            source.edges[edge.edge].display_owner_id;
                        const auto& container_owner = display_owner.empty()
                            ? edge.reference.owner_id : display_owner;
                        return candidate.kind == CandidateKind::Container &&
                            candidate.owner_id == container_owner &&
                            candidate.instance_path ==
                                edge.reference.instance_path &&
                            candidate.geometry == geometry;
                    })) {
                const auto& display_owner =
                    source.edges[edge.edge].display_owner_id;
                // An inactive owned Sketch is offered as its parent history
                // Container. Its native Sketch identity remains on the edge
                // for Sketcher and direct Tree-child interaction.
                result.push_back({CandidateKind::Container, edge.distance,
                    edge.edge,
                    display_owner.empty() ? edge.reference.owner_id : display_owner,
                    display_owner.empty() ? "sketch" : "",
                    edge.reference.instance_path, geometry});
            }
        }
        phase("edges",geometry);
        const auto source_point_allowed=[&](const kernel::ViewerPoint& point) {
            if(!query||geometry==CandidateGeometry::Display||reference_visibility_context)return true;
            // Original material vertices default to always_visible in native
            // reference storage, but are never painted as overlays. Select
            // their current display copies. Keep explicit Origin and derived
            // midpoint helpers supplied by the existing placement contract.
            const auto& key=point.reference.semantic_key;
            return key=="origin"||key.starts_with("origin:")||key.starts_with("midpoint:edge:");
        };
        if(!axes_only&&(!query||query->points))for (const auto& vertex : ordered_vertex_candidates_impl(
                source, ray_origin, ray_direction, world_tolerance,point_visible,source_point_allowed,
                query&&query->placement_axes&&geometry==CandidateGeometry::Display,
                query&&query->placement_axes?(geometry==CandidateGeometry::Display?display_index:reference_index):nullptr)) {
            if(geometry==CandidateGeometry::OriginalReference&&!reference_path_visible(vertex.reference))continue;
            if(geometry==CandidateGeometry::OriginalReference&&obsolete_state_reference(vertex.reference))continue;
            if (geometry == CandidateGeometry::OriginalReference &&
                vertex.reference.semantic_key.starts_with("point:") &&
                !data.displayed_points.contains(PickingMetadata::Impl::identity(vertex.reference))) continue;
            const auto kind = vertex.reference.semantic_key.starts_with(
                    "external_point:") ||
                    vertex.reference.semantic_key.starts_with("sketch_midpoint:") ||
                    vertex.reference.semantic_key.starts_with("sketch_intersection:") ||
                    vertex.reference.semantic_key.starts_with("sketch_curve_keypoint:")
                ? CandidateKind::SketchExternalReference
                : (vertex.reference.semantic_key.starts_with("point:") ||
                   vertex.reference.semantic_key.starts_with(
                       "corner_radius_handle:"))
                    ? CandidateKind::SketchPoint : CandidateKind::Vertex;
            result.push_back({kind, vertex.distance, vertex.point,
                              vertex.reference.owner_id, vertex.reference.semantic_key,
                              vertex.reference.instance_path, geometry});
            if(query)continue;
            if (vertex.reference.semantic_key ==
                "container:origin-marker") {
                // Clicking the characteristic origin dot confirms the same
                // solid container as clicking its wire.  Point-taking
                // commands can still consume the preceding exact Vertex
                // candidate from this one common ordered list.
                result.push_back({CandidateKind::Container, vertex.distance,
                    vertex.point, vertex.reference.owner_id, "solid",
                    vertex.reference.instance_path, geometry});
            }
            // A construction Point is deliberately both a history container
            // and a persisted point reference. Ordinary selection offers the
            // container; point-taking commands filter the same ordered list
            // to the Vertex candidate. This avoids a synthetic "point in a
            // point" UI object while preserving the real Origin child ID.
            constexpr std::string_view origin_suffix{":origin"};
            const auto& display_owner = source.points[vertex.point].display_owner_id;
            if (!display_owner.empty()) {
                const bool visible_datum = geometry == CandidateGeometry::Display &&
                    vertex.reference.semantic_key == "point" &&
                    display_owner == vertex.reference.owner_id &&
                    source.points[vertex.point].always_visible;
                result.push_back({CandidateKind::Container, vertex.distance,
                    vertex.point, display_owner, visible_datum ? "point" : "",
                    vertex.reference.instance_path, geometry, true});
            } else if (vertex.reference.semantic_key == "point" &&
                vertex.reference.owner_id.ends_with(origin_suffix)) {
                result.push_back({CandidateKind::Container, vertex.distance,
                    vertex.point,
                    vertex.reference.owner_id.substr(0,
                        vertex.reference.owner_id.size() - origin_suffix.size()),
                    "point", vertex.reference.instance_path, geometry});
            }
        }
        phase("points",geometry);
        if(!query||query->axes)for (const auto& axis : ordered_axis_candidates(
                source, ray_origin, ray_direction, world_tolerance)) {
            if(geometry==CandidateGeometry::OriginalReference&&!reference_path_visible(axis.reference))continue;
            if(geometry==CandidateGeometry::OriginalReference&&obsolete_state_reference(axis.reference))continue;
            if(geometry==CandidateGeometry::OriginalReference) {
                const bool solid_state_axis=kernel::solid_state_parent(axis.reference.semantic_key).has_value();
                const bool state_axis=solid_state_axis||(axis.reference.semantic_key.starts_with("sheet-state:from:")&&axis.reference.semantic_key.find(":axis:")!=std::string::npos);
                const bool profile_axis=axis.reference.semantic_key=="axis:primary"||axis.reference.semantic_key.starts_with("axis:profile:");
                const bool solid_datum=profile_axis||axis.reference.semantic_key.starts_with("centerline:from:")||axis.reference.semantic_key.starts_with("helical:rotation-axis:");
                const bool displayed=data.displayed_axes.contains(PickingMetadata::Impl::identity(axis.reference));
                // Original sheet references survive state changes for regeneration.
                // Offer just the marker visible on the current material.
                if(axis.reference.semantic_key.starts_with("sheet-opposite:sheet-bend-line:from:"))continue;
                if(!displayed&&(axis.reference.semantic_key.starts_with("sheet-bend-line:from:")||
                        axis.reference.semantic_key.starts_with("axis:sheet-roll:")))continue;
                if(!displayed&&(state_axis||(solid_datum&&std::ranges::any_of(mesh.triangle_references,[&](const auto& face) {
                    return face.instance_path==axis.reference.instance_path&&face.display_owner_id==axis.reference.owner_id&&
                        ((profile_axis&&face.semantic_key.starts_with("sheet-state:from:"))||kernel::solid_state_parent(face.semantic_key).has_value());
                }))))continue;
            }
            const auto kind = axis.reference.semantic_key.starts_with("sketch_axis:")
                ? CandidateKind::SketchAxis : CandidateKind::Axis;
            result.push_back({kind, axis.distance, axis.axis,
                              axis.reference.owner_id, axis.reference.semantic_key,
                              axis.reference.instance_path, geometry});
            if(query)continue;
            constexpr std::string_view entity_suffix{":entity"};
            if (axis.reference.semantic_key == "axis" &&
                axis.reference.owner_id.ends_with(entity_suffix)) {
                result.push_back({CandidateKind::Container, axis.distance, axis.axis,
                    axis.reference.owner_id.substr(0,
                        axis.reference.owner_id.size() - entity_suffix.size()),
                    "axis", axis.reference.instance_path, geometry});
            } else if(axis.reference.semantic_key=="axis" &&
                std::ranges::any_of(mesh.points,[&](const auto& point) {
                    return point.display_owner_id==axis.reference.owner_id &&
                        point.reference.owner_id==axis.reference.owner_id &&
                        point.reference.semantic_key=="point";
                })) {
                result.push_back({CandidateKind::Container,axis.distance,axis.axis,
                    axis.reference.owner_id,"axis",axis.reference.instance_path,geometry});
            }
        }
        phase("axes",geometry);
        if(axes_only)return;
        // The two axis hit corridors overlap in a square around their common
        // origin. Its point hit used to cover only the inscribed circle, so a
        // nearby creation click could silently bind just one coordinate.
        // Offer the real persisted Origin reference whenever both Sketch axes
        // are hit; keep both axes available for explicit candidate cycling.
        const double ray_squared=dot(ray_direction,ray_direction);
        if(ray_squared>1e-18)for(const auto index:data.external_origins[geometry==CandidateGeometry::Display?0:1]) {
            const auto& point=source.points[index];const auto& ref=point.reference;
            if(ref.semantic_key!="external_point:sketch_origin"||!ref.valid())continue;
            const auto matches=[&](const auto& candidate,const char* key) {
                return candidate.kind==CandidateKind::SketchAxis&&candidate.owner_id==ref.owner_id&&
                    candidate.instance_path==ref.instance_path&&candidate.geometry==geometry&&candidate.semantic_key==key;
            };
            if(!std::ranges::any_of(result,[&](const auto& c){return matches(c,"sketch_axis:x");})||
               !std::ranges::any_of(result,[&](const auto& c){return matches(c,"sketch_axis:y");}))continue;
            if(std::ranges::any_of(result,[&](const auto& c){return c.kind==CandidateKind::SketchExternalReference&&
                c.owner_id==ref.owner_id&&c.instance_path==ref.instance_path&&c.semantic_key==ref.semantic_key;}))continue;
            const double distance=dot(subtract(point.position,ray_origin),ray_direction)/ray_squared;
            if(distance>=0)result.push_back({CandidateKind::SketchExternalReference,distance,index,ref.owner_id,ref.semantic_key,ref.instance_path,geometry});
        }
    };
    append_geometry(mesh, CandidateGeometry::Display);
    phase("origins",CandidateGeometry::Display);
    if(!query||!query->display_prefix||query->axes)append_geometry(references, CandidateGeometry::OriginalReference);
    phase("origins",CandidateGeometry::OriginalReference);
    if(!query)for (const auto& dimension : ordered_dimension_candidates(
            mesh, ray_origin, ray_direction, world_tolerance)) {
        result.push_back({CandidateKind::Dimension, dimension.distance,
                          dimension.dimension, dimension.reference.owner_id,
                          dimension.reference.semantic_key,
                          dimension.reference.instance_path});
    }
    const double ray_length_squared = dot(ray_direction, ray_direction);
    if (!query && ray_length_squared > 1.0e-18) {
        for (std::size_t index = 0; index < mesh.constraint_markers.size(); ++index) {
            const auto& marker = mesh.constraint_markers[index];
            // Offset provenance is an annotation; edit/select the actual curve.
            if (marker.reference.semantic_key.starts_with("offset:")) continue;
            if (!marker.reference.valid()) continue;
            const double ray_parameter = dot(
                subtract(marker.position, ray_origin), ray_direction) /
                ray_length_squared;
            if (ray_parameter < 0.0) continue;
            const auto ray_point = add_scaled(
                ray_origin, ray_direction, ray_parameter);
            // The visible relation glyph is deliberately offset from its
            // geometric anchor so it does not cover the constrained point.
            // Give that same glyph a slightly wider hit corridor; otherwise
            // hovering the visible C/T/H/V letter misses the common candidate
            // list while hovering the invisible anchor succeeds.
            if (length(subtract(marker.position, ray_point)) <=
                    world_tolerance * 2.0) {
                result.push_back({CandidateKind::SketchConstraint, ray_parameter,
                    index, marker.reference.owner_id,
                    marker.reference.semantic_key,
                    marker.reference.instance_path});
            }
        }
    }
    std::stable_sort(result.begin(), result.end(), [&](const auto& left, const auto& right) {
        const auto point_container = [](const ViewerCandidate& candidate) {
            return candidate.kind == CandidateKind::Container &&
                candidate.semantic_key == "point";
        };
        if ((left.kind==CandidateKind::TemplateRegion)!=(right.kind==CandidateKind::TemplateRegion))
            return left.kind==CandidateKind::TemplateRegion;
        if (point_container(left) != point_container(right)) {
            return point_container(left);
        }
        if (viewer_candidate_priority(left) != viewer_candidate_priority(right)) {
            return viewer_candidate_priority(left) < viewer_candidate_priority(right);
        }
        if(query&&(left.kind==CandidateKind::Face||right.kind==CandidateKind::Face)) {
            // Visible faces already have a stable, depth-grouped occurrence
            // order. Keep that order in the mixed RMB list too; raw triangle
            // rounding must not undo the coincident-face tie policy.
            return left.kind==CandidateKind::Face&&right.kind!=CandidateKind::Face;
        }
        if(left.kind==CandidateKind::Container&&right.kind==CandidateKind::Container) {
            const auto result_curve=[&](const auto& candidate) {
                if(candidate.geometry!=CandidateGeometry::Display||candidate.geometry_index>=mesh.edges.size())return false;
                const auto& edge=mesh.edges[candidate.geometry_index];
                return edge.overlay&&edge.display_owner_id==candidate.owner_id&&edge.reference.instance_path==candidate.instance_path&&
                    (edge.reference.semantic_key.starts_with("wrap:sketch:")||edge.reference.semantic_key.starts_with("projection:curve:"));
            };
            // These result curves are painted above material occlusion. A
            // visible curve hit must select its owner before the solid under
            // that stroke; reference-taking candidate kinds remain unchanged.
            if(result_curve(left)!=result_curve(right))return result_curve(left);
            // The untrimmed stock and its profile can be closer than the
            // visible bore wall. Keep them available for cycling after the thread.
            if(visible_thread) {
                const auto on_thread=[&](const auto& candidate) {
                    return candidate.owner_id==visible_thread->owner&&candidate.instance_path==visible_thread->path;
                };
                if(on_thread(left)!=on_thread(right))return on_thread(left);
            }
        }
        if(visible_treatment&&left.kind==CandidateKind::Container&&right.kind==CandidateKind::Container) {
            // A narrow, actually hit treatment face must not lose ordinary
            // selection to its preceding Sketch within the wire tolerance.
            // Reference candidate kinds keep their existing ordering. Explicit
            // datum markers also retain their ordinary depth ordering.
            const auto rank=[&](const auto& candidate) {
                if(candidate.geometry==CandidateGeometry::Display&&candidate.owner_id==visible_treatment->first&&candidate.instance_path==visible_treatment->second)return 0;
                if(!candidate.semantic_key.empty()&&candidate.semantic_key!="sketch")return 0;
                const auto& points=candidate.geometry==CandidateGeometry::Display?mesh.points:references.points;
                if(candidate.geometry_index<points.size()) {
                    const auto& point=points[candidate.geometry_index];
                    if(point.display_owner_id==candidate.owner_id&&point.reference.instance_path==candidate.instance_path)return 0;
                }
                return 1;
            };
            if(rank(left)!=rank(right))return rank(left)<rank(right);
        }
        if (std::abs(left.distance - right.distance) > 1.0e-9) {
            return left.distance < right.distance;
        }
        if(left.kind==CandidateKind::SketchPoint&&right.kind==left.kind) {
            const auto auxiliary=[&](const auto& candidate) {
                const auto& points=candidate.geometry==CandidateGeometry::Display?mesh.points:references.points;
                return candidate.geometry_index<points.size()&&points[candidate.geometry_index].construction;
            };
            // A profile endpoint can coincide with its fixed construction
            // anchor (zero correction). Prefer the actual profile point;
            // the anchor remains available through ordinary candidate cycling.
            if(auxiliary(left)!=auxiliary(right))return !auxiliary(left);
        }
        return false;
    });
    return result;
}

std::optional<ViewerCandidate> occurrence_candidate(
    const zima::kernel::ViewerMesh& mesh, const std::string& instance_path) {
    if (instance_path.empty()) return std::nullopt;
    const auto find_in = [&](const auto& references, CandidateGeometry geometry)
        -> std::optional<ViewerCandidate> {
        const auto triangle = std::find_if(
        references.begin(), references.end(),
        [&](const zima::kernel::FaceReference& reference) {
            return reference.instance_path.starts_with(instance_path) &&
                (geometry == CandidateGeometry::Display || reference.valid());
        });
        if (triangle == references.end()) return std::nullopt;
        return ViewerCandidate{
            CandidateKind::Occurrence, 0.0,
            static_cast<std::size_t>(std::distance(references.begin(), triangle)),
            {}, {}, instance_path, geometry};
    };
    if (auto displayed = find_in(mesh.triangle_references,
            CandidateGeometry::Display)) return displayed;
    if (auto original = find_in(mesh.original_references.triangle_references,
            CandidateGeometry::OriginalReference)) return original;
    // A skeleton can consist entirely of authored wires. It has no face index.
    ViewerCandidate wire{CandidateKind::Occurrence, 0.0, std::numeric_limits<std::size_t>::max(),
        {}, {}, instance_path, CandidateGeometry::Display};
    if (std::ranges::any_of(mesh.edges, [&](const auto& edge) {
            return candidate_recolors_wire_edge(wire,edge);
        })) return wire;
    return std::nullopt;
}

bool matches_selection_filter(const ViewerCandidate& candidate, SelectionFilter filter) {
    const auto kind = candidate.kind;
    switch (filter) {
        case SelectionFilter::All: return true;
        case SelectionFilter::Faces: return kind == CandidateKind::Face;
        case SelectionFilter::Points:
            return kind == CandidateKind::Vertex || kind == CandidateKind::SketchPoint ||
                (kind == CandidateKind::SketchExternalReference &&
                 candidate.semantic_key.starts_with("external_point:"));
        case SelectionFilter::Axes:
            return kind == CandidateKind::Axis || kind == CandidateKind::SketchAxis;
        case SelectionFilter::Planes: return kind == CandidateKind::Plane;
        case SelectionFilter::Curves:
            return kind == CandidateKind::Edge || kind == CandidateKind::SketchSegment ||
                kind == CandidateKind::SketchCurve || kind == CandidateKind::SketchTrimPiece ||
                (kind == CandidateKind::SketchExternalReference &&
                 !candidate.semantic_key.starts_with("external_point:"));
        case SelectionFilter::Origins:
            return (kind == CandidateKind::Vertex || kind == CandidateKind::SketchPoint ||
                    kind == CandidateKind::SketchExternalReference) &&
                (candidate.semantic_key == "origin" || candidate.semantic_key == "origin:point" ||
                 candidate.semantic_key == "point:sketch_origin" ||
                 candidate.semantic_key == "external_point:sketch_origin");
    }
    return false;
}

std::vector<ViewerCandidate> filter_candidates(
    const std::vector<ViewerCandidate>& candidates,
    const std::vector<CandidateKind>& allowed_kinds) {
    std::vector<ViewerCandidate> result;
    std::copy_if(candidates.begin(), candidates.end(), std::back_inserter(result),
        [&](const ViewerCandidate& candidate) {
            return std::find(allowed_kinds.begin(), allowed_kinds.end(), candidate.kind)
                != allowed_kinds.end();
        });
    return result;
}

std::vector<ViewerCandidate> filter_candidates(
    const std::vector<ViewerCandidate>& candidates,
    const std::vector<CandidateKind>& allowed_kinds,
    const std::function<bool(const ViewerCandidate&)>& candidate_filter) {
    auto result = filter_candidates(candidates, allowed_kinds);
    if (candidate_filter) {
        std::erase_if(result, [&](const auto& candidate) {
            return !candidate_filter(candidate);
        });
    }
    return result;
}

std::optional<ViewerCandidate> container_candidate(
    const zima::kernel::ViewerMesh& mesh, const std::string& owner_id,
    const std::string& instance_path) {
    if (owner_id.empty()) return std::nullopt;
    const auto find_in = [&](const auto& references, CandidateGeometry geometry)
        -> std::optional<ViewerCandidate> {
        const auto triangle = std::find_if(
        references.begin(), references.end(),
        [&](const zima::kernel::FaceReference& reference) {
            return reference.valid() && reference.semantic_key != "plane" &&
                (source_face_owner(reference) == owner_id ||
                (geometry==CandidateGeometry::Display&&reference.display_owner_id==owner_id)) &&
                reference.instance_path == instance_path;
        });
        if (triangle == references.end()) return std::nullopt;
        return ViewerCandidate{
            CandidateKind::Container, 0.0,
            static_cast<std::size_t>(std::distance(references.begin(), triangle)),
            owner_id, {}, triangle->instance_path, geometry,
        };
    };
    if (auto display = find_in(
            mesh.triangle_references, CandidateGeometry::Display)) return display;
    if (auto original = find_in(
            mesh.original_references.triangle_references,
            CandidateGeometry::OriginalReference)) return original;
    const auto find_point = [&](const auto& points, CandidateGeometry geometry)
        -> std::optional<ViewerCandidate> {
        constexpr std::string_view origin_suffix{":origin"};
        const std::string point_origin_id = owner_id + std::string(origin_suffix);
        const auto point = std::find_if(points.begin(), points.end(),
            [&](const zima::kernel::ViewerPoint& value) {
                return value.reference.semantic_key == "point" &&
                    value.reference.owner_id == point_origin_id &&
                    value.reference.instance_path == instance_path;
            });
        if (point == points.end()) return std::nullopt;
        return ViewerCandidate{CandidateKind::Container, 0.0,
            static_cast<std::size_t>(std::distance(points.begin(), point)),
            owner_id, "point", point->reference.instance_path, geometry};
    };
    if (auto original_point = find_point(
            mesh.original_references.points,
            CandidateGeometry::OriginalReference)) return original_point;
    if (auto display_point = find_point(
            mesh.points, CandidateGeometry::Display)) return display_point;
    const std::string entity_id = owner_id + ":entity";
    const auto find_axis = [&](const auto& axes, CandidateGeometry geometry)
        -> std::optional<ViewerCandidate> {
        const auto axis = std::find_if(axes.begin(), axes.end(), [&](const auto& value) {
            return (value.reference.owner_id == entity_id ||
                    value.reference.owner_id == owner_id) &&
                value.reference.semantic_key == "axis" &&
                value.reference.instance_path == instance_path;
        });
        if (axis == axes.end()) return std::nullopt;
        return ViewerCandidate{CandidateKind::Container, 0.0,
            static_cast<std::size_t>(std::distance(axes.begin(), axis)),
            owner_id, "axis", instance_path, geometry};
    };
    if (auto original_axis = find_axis(mesh.original_references.axes,
            CandidateGeometry::OriginalReference)) return original_axis;
    if (auto display_axis = find_axis(mesh.axes,
            CandidateGeometry::Display)) return display_axis;
    const auto find_plane = [&](const auto& references, CandidateGeometry geometry)
        -> std::optional<ViewerCandidate> {
        const auto plane = std::find_if(references.begin(), references.end(),
            [&](const auto& value) {
                return (value.owner_id == entity_id || value.owner_id == owner_id) &&
                    value.semantic_key == "plane" &&
                    value.instance_path == instance_path;
            });
        if (plane == references.end()) return std::nullopt;
        return ViewerCandidate{CandidateKind::Container, 0.0,
            static_cast<std::size_t>(std::distance(references.begin(), plane)),
            owner_id, "plane", instance_path, geometry};
    };
    if (auto original_plane = find_plane(
            mesh.original_references.triangle_references,
            CandidateGeometry::OriginalReference)) return original_plane;
    if (auto display_plane = find_plane(
            mesh.triangle_references, CandidateGeometry::Display)) {
        return display_plane;
    }
    const auto display_owned_edge = std::find_if(
        mesh.edges.begin(), mesh.edges.end(),
        [&](const zima::kernel::ViewerEdge& edge) {
            return edge.display_owner_id == owner_id &&
                edge.reference.instance_path == instance_path;
        });
    if (display_owned_edge != mesh.edges.end()) {
        return ViewerCandidate{CandidateKind::Container, 0.0,
            static_cast<std::size_t>(
                std::distance(mesh.edges.begin(), display_owned_edge)),
            owner_id, {}, instance_path, CandidateGeometry::Display};
    }
    const auto display_owned_point=std::ranges::find_if(mesh.points,[&](const auto& point) {
        return point.display_owner_id==owner_id && point.reference.instance_path==instance_path;
    });
    if(display_owned_point!=mesh.points.end())return ViewerCandidate{CandidateKind::Container,0.0,
        static_cast<std::size_t>(std::distance(mesh.points.begin(),display_owned_point)),
        owner_id,{},instance_path,CandidateGeometry::Display};
    const auto sketch_edge = std::find_if(mesh.edges.begin(), mesh.edges.end(),
        [&](const zima::kernel::ViewerEdge& edge) {
            const auto& key = edge.reference.semantic_key;
            return edge.reference.owner_id == owner_id &&
                edge.reference.instance_path == instance_path &&
                (key.starts_with("segment:") || key.starts_with("circle:") ||
                 key.starts_with("arc:") || key.starts_with("ellipse:") ||
                 key.starts_with("corner_radius:") ||
                 key.starts_with("elliptical_arc:") ||
                 key.starts_with("bspline:") || key.starts_with("text:"));
        });
    if (sketch_edge == mesh.edges.end()) return std::nullopt;
    return ViewerCandidate{CandidateKind::Container, 0.0,
        static_cast<std::size_t>(std::distance(mesh.edges.begin(), sketch_edge)),
        owner_id, "sketch", instance_path, CandidateGeometry::Display};
}

}  // namespace zima::viewer
