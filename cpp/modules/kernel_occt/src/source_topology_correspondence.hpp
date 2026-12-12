// Included in the OCCT adapter after PrimitiveData. This is calculation-time
// rebinding of existing identities, not a new persistent naming scheme.
namespace source_topology_correspondence {
using Shapes=NCollection_IndexedMap<TopoDS_Shape,TopTools_ShapeMapHasher>;
using Ancestors=NCollection_IndexedDataMap<TopoDS_Shape,
    NCollection_List<TopoDS_Shape>,TopTools_ShapeMapHasher>;

inline std::string encode(std::string_view value) {
    return std::to_string(value.size())+":"+std::string(value);
}
inline std::string field(std::string_view& text) {
    const auto colon=text.find(':');
    std::size_t length{};
    if(colon==text.npos||colon==0)throw std::invalid_argument("Invalid topology ancestry");
    const auto parsed=std::from_chars(text.data(),text.data()+colon,length);
    if(parsed.ec!=std::errc{}||parsed.ptr!=text.data()+colon||length>text.size()-colon-1)
        throw std::invalid_argument("Invalid topology ancestry length");
    auto result=std::string(text.substr(colon+1,length));
    text.remove_prefix(colon+1+length);
    return result;
}
template<class Reference> std::string token(const Reference& reference) {
    return encode(reference.owner_id)+encode(reference.semantic_key)+encode(reference.instance_path);
}
inline std::set<std::string> roots(const std::string& value,unsigned depth=0) {
    if(depth>32)throw std::invalid_argument("Topology ancestry is too deep");
    std::string_view text(value);
    const auto owner=field(text),key=field(text),path=field(text);
    if(!text.empty())throw std::invalid_argument("Invalid topology ancestry suffix");
    std::string_view semantic(key);
    if(semantic.starts_with("boolean:"))for(const auto marker:{":split-face:from:",":merged-face:from:"}) {
        const auto at=semantic.find(marker);
        if(at==semantic.npos)continue;
        semantic.remove_prefix(at+std::string_view(marker).size());
        std::set<std::string> result;
        while(!semantic.empty()&&semantic.front()>='0'&&semantic.front()<='9') {
            const auto parents=roots(field(semantic),depth+1);
            result.insert(parents.begin(),parents.end());
        }
        if(result.empty())throw std::invalid_argument("Topology ancestry has no parent");
        return result;
    }
    for(const auto prefix:{"boundary-union:add:","boundary-composition:signed:"})
        if(semantic.starts_with(prefix)) {
            const auto at=semantic.find(":parent:");
            if(at!=semantic.npos) {
                semantic.remove_prefix(at+8);
                return roots(field(semantic),depth+1);
            }
        }
    return {value};
}
// Only an internal incidence anchor. Persisted Start/End identities are never
// rewritten. Both branches must have one coincident oriented analytic support
// in this calculation before their common authored curve can anchor incidence.
inline std::string family(const std::string& value) {
    std::string_view text(value);
    const auto owner=field(text),key=field(text),path=field(text);
    for(const auto prefix:{"generated:thin:outside:from:","generated:thin:inside:from:","generated:"})
        if(std::string_view(key).starts_with(prefix))
            if(auto parent=feature_side_parent(std::string_view(key).substr(std::string_view(prefix).size()))) {
                parent->side=FeatureSide::Start;
                return encode(owner)+encode(std::string(prefix)+feature_side_parent_key(*parent))+encode(path);
            }
    return {};
}
inline bool same_oriented_support(const TopoDS_Face& a,const TopoDS_Face& b,double tolerance) {
    const BRepAdaptor_Surface x(a),y(b);
    if(x.GetType()!=y.GetType())return false;
    if(x.GetType()==GeomAbs_Plane) {
        const auto u=x.Plane(),v=y.Plane();
        const auto n=u.Axis().Direction(),m=v.Axis().Direction();
        const auto side=[](const auto& face){return face.Orientation()==TopAbs_REVERSED?-1.:1.;};
        return n.IsParallel(m,1.e-10)&&u.Distance(v.Location())<=tolerance&&
            n.Dot(m)*side(a)*side(b)>0.;
    }
    if(x.GetType()==GeomAbs_Cylinder) {
        const auto u=x.Cylinder(),v=y.Cylinder();
        return u.Axis().Direction().IsParallel(v.Axis().Direction(),1.e-10)&&
            gp_Vec(u.Location(),v.Location()).Crossed(gp_Vec(u.Axis().Direction())).Magnitude()<=tolerance&&
            std::abs(u.Radius()-v.Radius())<=tolerance&&a.Orientation()==b.Orientation();
    }
    return false;
}
inline std::string encode_set(const std::set<std::string>& values) {
    std::string result;
    for(const auto& value:values)result+=encode(value);
    return result;
}

inline std::set<std::string> continuous_sources(const ViewerReferenceGeometry& geometry,double tolerance) {
    std::map<std::string,std::map<std::string,std::vector<const SurfaceGeometry*>>> sources;
    const FaceReference* previous{};
    for(const auto& reference:geometry.triangle_references) {
        // Packed display tags share immutable exact face records. Revisit a
        // support only when its record changes, not for each of its triangles.
        if(previous==&reference)continue;
        previous=&reference;
        const auto key=token(reference),group=family(key);
        if(!group.empty())sources[group][key].push_back(reference.surface.get());
    }
    const auto subtract=[](Vec3 a,Vec3 b){return Vec3{a.x-b.x,a.y-b.y,a.z-b.z};};
    const auto dot=[](Vec3 a,Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;};
    const auto equivalent=[&](const SurfaceGeometry& a,const SurfaceGeometry& b) {
        if(a.kind!=b.kind)return false;
        const double alignment=dot(a.axis,b.axis);
        if(std::abs(std::abs(alignment)-1.)>1.e-10)return false;
        const auto delta=subtract(b.origin,a.origin);
        const double axial=dot(delta,a.axis);
        if(a.kind==SurfaceGeometry::Kind::Plane)
            return std::abs(axial)<=tolerance&&alignment*(a.reversed?-1.:1.)*(b.reversed?-1.:1.)>0.;
        if(a.kind==SurfaceGeometry::Kind::Cylinder) {
            const auto perpendicular=subtract(delta,{axial*a.axis.x,axial*a.axis.y,axial*a.axis.z});
            return dot(perpendicular,perpendicular)<=tolerance*tolerance&&
                std::abs(a.radius-b.radius)<=tolerance&&a.reversed==b.reversed;
        }
        return false;
    };
    std::set<std::string> result;
    for(const auto& [key,parents]:sources)if(parents.size()==2) {
        const auto* first=parents.begin()->second.front();
        if(!first)continue;
        bool valid=true;
        for(const auto& [identity,surfaces]:parents)for(const auto* surface:surfaces)
            valid=valid&&surface&&equivalent(*first,*surface);
        if(valid)result.insert(key);
    }
    return result;
}

struct Graph {
    Shapes faces,edges,vertices;
    std::vector<std::string> face_keys,edge_keys,vertex_keys;
    std::map<std::string,std::vector<int>> by_face,by_edge,by_vertex;
    template<class Geometry> Graph(const Geometry& data,std::span<const std::string> owners,double tolerance,
            const std::set<std::string>& source_continuations) {
        TopExp::MapShapes(data.shape,TopAbs_FACE,faces);
        TopExp::MapShapes(data.shape,TopAbs_EDGE,edges);
        TopExp::MapShapes(data.shape,TopAbs_VERTEX,vertices);
        std::vector<std::set<std::string>> ancestry(faces.Extent()+1);
        std::map<std::string,std::set<int>> families;
        std::map<std::string,std::set<std::string>> family_parents;
        for(const auto& face:data.faces)if(const int index=faces.FindIndex(face.shape)) {
            const auto parents=roots(token(face.reference));
            ancestry[index].insert(parents.begin(),parents.end());
            for(const auto& parent:parents)if(const auto key=family(parent);!key.empty()) {
                families[key].insert(index);family_parents[key].insert(parent);
            }
        }
        std::set<std::string> continuous=source_continuations;
        for(const auto& [key,indices]:families) {
            if(family_parents[key].size()!=2)continue;
            const auto& first=TopoDS::Face(faces(*indices.begin()));
            if(std::ranges::all_of(indices,[&](int index) {
                    return same_oriented_support(first,TopoDS::Face(faces(index)),tolerance);
                }))continuous.insert(key);
        }
        std::map<std::string,std::size_t> ages;
        for(std::size_t i=0;i<owners.size();++i)ages.try_emplace(owners[i],i);
        const auto rank=[&](const std::string& value) {
            std::string_view text(value);const auto owner=field(text);
            const auto age=ages.find(owner);
            return std::tuple{age==ages.end()?~std::size_t{}:age->second,value.size(),value};
        };
        face_keys.resize(faces.Extent()+1);
        for(int i=1;i<=faces.Extent();++i) {
            if(ancestry[i].empty())throw std::invalid_argument("Boundary face has no authored ancestry");
            for(auto parent:ancestry[i]) {
                const auto key=family(parent);
                if(continuous.contains(key))parent=key;
                if(face_keys[i].empty()||rank(parent)<rank(face_keys[i]))face_keys[i]=std::move(parent);
            }
        }
        Ancestors edge_faces,vertex_faces;
        TopExp::MapShapesAndAncestors(data.shape,TopAbs_EDGE,TopAbs_FACE,edge_faces);
        TopExp::MapShapesAndAncestors(data.shape,TopAbs_VERTEX,TopAbs_FACE,vertex_faces);
        const auto incidence=[&](const auto& shape,const auto& parents) {
            std::set<std::string> keys;
            if(const int index=parents.FindIndex(shape))
                for(NCollection_List<TopoDS_Shape>::Iterator it(parents.FindFromIndex(index));it.More();it.Next())
                    keys.insert(face_keys.at(faces.FindIndex(it.Value())));
            return encode_set(keys);
        };
        edge_keys.resize(edges.Extent()+1);
        for(int i=1;i<=edges.Extent();++i) {
            auto key=encode(incidence(edges(i),edge_faces));
            std::set<std::string> ends;
            for(TopExp_Explorer it(edges(i),TopAbs_VERTEX);it.More();it.Next())ends.insert(incidence(it.Current(),vertex_faces));
            key+=encode_set(ends);
            edge_keys[i]=key;by_edge[key].push_back(i);
        }
        // Full loop/edge incidence disambiguates disconnected fragments of
        // the same source face. Neither enumeration nor coordinates name them.
        for(int i=1;i<=faces.Extent();++i) {
            std::multiset<std::string> loops;
            for(TopExp_Explorer wire(faces(i),TopAbs_WIRE);wire.More();wire.Next()) {
                std::multiset<std::string> keys;
                for(TopExp_Explorer edge(wire.Current(),TopAbs_EDGE);edge.More();edge.Next())
                    keys.insert(edge_keys.at(edges.FindIndex(edge.Current())));
                std::string loop;for(const auto& key:keys)loop+=encode(key);
                loops.insert(std::move(loop));
            }
            auto key=encode(face_keys[i]);for(const auto& loop:loops)key+=encode(loop);
            by_face[key].push_back(i);
        }
        Ancestors vertex_edges;
        TopExp::MapShapesAndAncestors(data.shape,TopAbs_VERTEX,TopAbs_EDGE,vertex_edges);
        vertex_keys.resize(vertices.Extent()+1);
        for(int i=1;i<=vertices.Extent();++i) {
            std::set<std::string> keys;
            if(const int index=vertex_edges.FindIndex(vertices(i)))
                for(NCollection_List<TopoDS_Shape>::Iterator edge(vertex_edges.FindFromIndex(index));edge.More();edge.Next())
                    keys.insert(edge_keys.at(edges.FindIndex(edge.Value())));
            auto key=encode_set(keys);vertex_keys[i]=key;by_vertex[key].push_back(i);
        }
    }
};

struct Statistics {std::size_t faces{},edges{},vertices{};};
// Transfer only unique source-incidence correspondences. New, removed and
// ambiguous fragments retain the current calculation's own identities. The
// original references remain distinct aliases of their actual bounded shape.
template<class Geometry> Statistics retain(const Geometry& previous,Geometry& current,
        std::span<const std::string> owners,double tolerance,
        const ViewerReferenceGeometry& previous_sources={},const ViewerReferenceGeometry& current_sources={}) try {
    const std::set<std::string> active_owners(owners.begin(),owners.end());
    const auto all_present=[&](const auto& source,const auto& target) {
        std::set<std::string> existing;
        for(const auto& item:target)existing.insert(token(item.reference));
        return std::ranges::all_of(source,[&](const auto& item) {
            return !active_owners.contains(item.reference.owner_id)||existing.contains(token(item.reference));
        });
    };
    // Existing aliases are authoritative in append() below. When every
    // eligible source alias already survives, no incidence reconstruction
    // can add anything. Keep the current bounded domains exactly as they are.
    if(all_present(previous.faces,current.faces)&&all_present(previous.edges,current.edges)&&
            all_present(previous.vertices,current.vertices))return {};
    const auto old_continuations=continuous_sources(previous_sources,tolerance);
    const auto new_continuations=continuous_sources(current_sources,tolerance);
    std::set<std::string> continuations;
    std::set_intersection(old_continuations.begin(),old_continuations.end(),
        new_continuations.begin(),new_continuations.end(),std::inserter(continuations,continuations.end()));
    const Graph old(previous,owners,tolerance,continuations),now(current,owners,tolerance,continuations);
    Statistics count;
    const auto append=[&](const auto& old_members,const auto& new_members,const auto& old_keys,
            const auto& new_keys,const auto& sources,auto& target,std::size_t& total) {
        std::vector<int> mapped(old_members.Extent()+1);
        for(const auto& [key,indices]:old_keys)if(indices.size()==1)
            if(const auto found=new_keys.find(key);found!=new_keys.end()&&found->second.size()==1)
                mapped[indices.front()]=found->second.front();
        std::map<std::string,std::set<int>> existing;
        for(const auto& value:target)existing[token(value.reference)].insert(new_members.FindIndex(value.shape));
        std::set<std::string> incomplete;
        for(const auto& value:sources) {
            const int index=old_members.FindIndex(value.shape);
            if(!index||!mapped[index])incomplete.insert(token(value.reference));
        }
        for(const auto& value:sources) {
            if(!active_owners.contains(value.reference.owner_id))continue;
            const int index=old_members.FindIndex(value.shape);
            if(!index||!mapped[index])continue;
            const auto key=token(value.reference);
            // A currently surviving alias is authoritative. Never redirect it
            // to a different fragment or enlarge its existing domain.
            if(existing.contains(key)||incomplete.contains(key))continue;
            auto reference=value.reference;
            if constexpr(std::is_same_v<std::decay_t<decltype(reference)>,FaceReference>) {
                reference.surface.reset();reference.contour_surface.reset();reference.exact_surface.reset();
                reference.measured_area.reset();reference.continuation_group.reset();
            }
            target.push_back({new_members(mapped[index]),std::move(reference)});
            ++total;
        }
    };
    append(old.faces,now.faces,old.by_face,now.by_face,previous.faces,current.faces,count.faces);
    append(old.edges,now.edges,old.by_edge,now.by_edge,previous.edges,current.edges,count.edges);
    append(old.vertices,now.vertices,old.by_vertex,now.by_vertex,previous.vertices,current.vertices,count.vertices);
    return count;
} catch(const std::invalid_argument&) {
    // Unknown or incomplete ancestry is not a correspondence proof. Leave
    // normal reference resolution responsible for reporting an unresolved
    // dependency; an optional alias must not invalidate otherwise valid material.
    return {};
}
} // namespace source_topology_correspondence
