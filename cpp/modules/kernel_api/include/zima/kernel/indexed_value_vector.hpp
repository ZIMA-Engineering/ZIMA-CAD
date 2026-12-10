#pragma once

#include <algorithm>
#include <compare>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

namespace zima::kernel {

// Published triangle tags often repeat a complete immutable record many times.
// Keep exact records and 32-bit array-local indices; these indices are never
// persisted identities. Ordinary mutable vector access detaches and expands,
// so changing one triangle cannot change another triangle or a saved snapshot.
template<class T, class Same> class IndexedValueVector {
    struct Packed { std::vector<T> values; std::vector<std::uint32_t> indices; };
    std::vector<T> flat_;
    std::shared_ptr<Packed> packed_;

    void expand() {
        if(!packed_)return;
        std::vector<T> next;next.reserve(packed_->indices.size());
        for(auto index:packed_->indices)next.push_back(packed_->values[index]);
        flat_=std::move(next);packed_.reset();
    }
    Packed& writable_packed() {
        if(!packed_)compact();
        if(packed_.use_count()!=1)packed_=std::make_shared<Packed>(*packed_);
        return *packed_;
    }
public:
    using value_type=T;
    using size_type=std::size_t;
    using difference_type=std::ptrdiff_t;
    using iterator=typename std::vector<T>::iterator;
    class const_iterator {
        const IndexedValueVector* owner_{};difference_type index_{};
        friend class IndexedValueVector;
        const_iterator(const IndexedValueVector* owner,difference_type index):owner_(owner),index_(index){}
    public:
        using value_type=T;using difference_type=std::ptrdiff_t;
        using pointer=const T*;using reference=const T&;
        using iterator_category=std::random_access_iterator_tag;
        using iterator_concept=std::random_access_iterator_tag;
        const_iterator()=default;
        reference operator*()const{return (*owner_)[static_cast<size_type>(index_)];}
        pointer operator->()const{return &**this;}
        reference operator[](difference_type n)const{return *(*this+n);}
        const_iterator& operator++(){++index_;return *this;}
        const_iterator operator++(int){auto old=*this;++*this;return old;}
        const_iterator& operator--(){--index_;return *this;}
        const_iterator operator--(int){auto old=*this;--*this;return old;}
        const_iterator& operator+=(difference_type n){index_+=n;return *this;}
        const_iterator& operator-=(difference_type n){index_-=n;return *this;}
        friend const_iterator operator+(const_iterator i,difference_type n){return i+=n;}
        friend const_iterator operator+(difference_type n,const_iterator i){return i+=n;}
        friend const_iterator operator-(const_iterator i,difference_type n){return i-=n;}
        friend difference_type operator-(const_iterator a,const_iterator b){return a.index_-b.index_;}
        bool operator==(const const_iterator&)const=default;
        auto operator<=>(const const_iterator& other)const{return index_<=>other.index_;}
    };
    IndexedValueVector()=default;
    IndexedValueVector(std::vector<T> values):flat_(std::move(values)){}
    IndexedValueVector(std::initializer_list<T> values):flat_(values){}
    explicit IndexedValueVector(size_type count):flat_(count){}
    IndexedValueVector(size_type count,const T& value):flat_(count,value){}
    template<std::input_iterator It> IndexedValueVector(It first,It last):flat_(first,last){}
    IndexedValueVector& operator=(std::vector<T> values){flat_=std::move(values);packed_.reset();return *this;}
    IndexedValueVector& operator=(std::initializer_list<T> values){flat_=values;packed_.reset();return *this;}

    [[nodiscard]] size_type size()const{return packed_?packed_->indices.size():flat_.size();}
    [[nodiscard]] bool empty()const{return size()==0;}
    [[nodiscard]] const T& operator[](size_type i)const{return packed_?packed_->values[packed_->indices[i]]:flat_[i];}
    [[nodiscard]] T& operator[](size_type i){expand();return flat_[i];}
    [[nodiscard]] const T& at(size_type i)const{if(i>=size())throw std::out_of_range("Reference index out of range");return (*this)[i];}
    [[nodiscard]] T& at(size_type i){expand();return flat_.at(i);}
    [[nodiscard]] const T& front()const{return (*this)[0];}
    [[nodiscard]] T& front(){expand();return flat_.front();}
    [[nodiscard]] const T& back()const{return (*this)[size()-1];}
    [[nodiscard]] T& back(){expand();return flat_.back();}
    [[nodiscard]] const_iterator begin()const{return {this,0};}
    [[nodiscard]] const_iterator end()const{return {this,static_cast<difference_type>(size())};}
    [[nodiscard]] const_iterator cbegin()const{return begin();}
    [[nodiscard]] const_iterator cend()const{return end();}
    [[nodiscard]] iterator begin(){expand();return flat_.begin();}
    [[nodiscard]] iterator end(){expand();return flat_.end();}
    // Identity of immutable storage, for existing append-only cache guards.
    [[nodiscard]] const void* storage_identity()const{return packed_?static_cast<const void*>(packed_.get()):flat_.data();}
    [[nodiscard]] bool indexed()const{return bool(packed_);}
    [[nodiscard]] size_type record_count()const{return packed_?packed_->values.size():flat_.size();}
    [[nodiscard]] size_type capacity()const{return packed_?packed_->indices.capacity():flat_.capacity();}
    void clear(){flat_.clear();packed_.reset();}
    void reserve(size_type n){if(packed_)writable_packed().indices.reserve(n);else flat_.reserve(n);}
    void resize(size_type n){expand();flat_.resize(n);}
    void resize(size_type n,T value){expand();flat_.resize(n,value);}
    // Removing an annotation suffix never edits the surviving records. Keep
    // their packed representation; detach only the index/record table when a
    // retained reader shares it. Ordinary mutable access still expands.
    void truncate(size_type n) {
        if(n>size())throw std::out_of_range("Reference index out of range");
        if(n==size())return;
        if(n==0){clear();return;}
        if(packed_) {
            auto& p=writable_packed();p.indices.resize(n);
            // Compaction and every packed append preserve increasing record
            // indices. Release the now-unreachable suffix as well, so repeated
            // annotation replacement cannot retain old exact supports forever.
            p.values.resize(static_cast<size_type>(p.indices.back())+1);
        }
        else flat_.resize(n);
    }
    void push_back(T value){expand();flat_.push_back(std::move(value));}
    template<class... Args> T& emplace_back(Args&&... args){auto value=T(std::forward<Args>(args)...);expand();return flat_.emplace_back(std::move(value));}
    void pop_back(){expand();flat_.pop_back();}
    void assign(size_type n,T value){flat_.assign(n,value);packed_.reset();}
    template<std::input_iterator It> void assign(It first,It last){std::vector<T> next(first,last);flat_=std::move(next);packed_.reset();}
    void assign(std::initializer_list<T> values){*this=values;}
    iterator insert(typename std::vector<T>::const_iterator where,const T& value){return flat_.insert(where,value);}
    iterator insert(typename std::vector<T>::const_iterator where,T&& value){return flat_.insert(where,std::move(value));}
    iterator insert(typename std::vector<T>::const_iterator where,size_type n,const T& value){return flat_.insert(where,n,value);}
    template<std::input_iterator It> iterator insert(typename std::vector<T>::const_iterator where,It first,It last){return flat_.insert(where,first,last);}
    iterator insert(typename std::vector<T>::const_iterator where,std::initializer_list<T> values){return flat_.insert(where,values);}
    iterator erase(typename std::vector<T>::const_iterator where){return flat_.erase(where);}
    iterator erase(typename std::vector<T>::const_iterator first,typename std::vector<T>::const_iterator last){return flat_.erase(first,last);}
    void swap(IndexedValueVector& other)noexcept{flat_.swap(other.flat_);packed_.swap(other.packed_);}
    void shrink_to_fit(){if(packed_){auto& p=writable_packed();p.values.shrink_to_fit();p.indices.shrink_to_fit();}else flat_.shrink_to_fit();}

    void compact() {
        if(packed_)return;
        auto next=std::make_shared<Packed>();next->indices.reserve(flat_.size());
        for(const auto& value:flat_) {
            if(next->values.empty()||!Same{}(next->values.back(),value)) {
                if(next->values.size()>=std::numeric_limits<std::uint32_t>::max())throw std::length_error("Too many reference records");
                next->values.push_back(value);
            }
            next->indices.push_back(static_cast<std::uint32_t>(next->values.size()-1));
        }
        packed_=std::move(next);std::vector<T>().swap(flat_);
    }
    void reserve_indexed(size_type n){writable_packed().indices.reserve(n);}
    void append_repeated(size_type n,T value) {
        if(n==0)return;
        auto& p=writable_packed();
        if(p.values.size()>=std::numeric_limits<std::uint32_t>::max())throw std::length_error("Too many reference records");
        const auto index=static_cast<std::uint32_t>(p.values.size());
        p.values.push_back(std::move(value));p.indices.insert(p.indices.end(),n,index);
    }
    // Transform each complete record, without conflating equal topology labels
    // that have different exact supports or per-triangle presentation metadata.
    template<class Fn> void transform_records(Fn&& fn) {
        if(packed_){for(auto& value:writable_packed().values)fn(value);}
        else for(auto& value:flat_)fn(value);
    }
    template<class Fn> void append_transformed(const IndexedValueVector& source,Fn&& fn) {
        if(&source==this){const auto copy=source;append_transformed(copy,std::forward<Fn>(fn));return;}
        auto& p=writable_packed();
        if(source.packed_) {
            if(source.packed_->values.size()>std::numeric_limits<std::uint32_t>::max()-p.values.size())throw std::length_error("Too many reference records");
            const auto offset=static_cast<std::uint32_t>(p.values.size());
            for(auto value:source.packed_->values){fn(value);p.values.push_back(std::move(value));}
            for(auto index:source.packed_->indices)p.indices.push_back(offset+index);
        }else {
            for(size_type first=0;first<source.flat_.size();) {
                size_type last=first+1;
                while(last<source.flat_.size()&&Same{}(source.flat_[first],source.flat_[last]))++last;
                auto value=source.flat_[first];fn(value);append_repeated(last-first,value);first=last;
            }
        }
    }
    bool operator==(const IndexedValueVector& other)const{return size()==other.size()&&std::equal(begin(),end(),other.begin());}
    bool operator==(const std::vector<T>& other)const{return size()==other.size()&&std::equal(begin(),end(),other.begin());}
};
} // namespace zima::kernel
