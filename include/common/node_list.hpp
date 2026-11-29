#ifndef CITU_NODE_LIST_HPP
#define CITU_NODE_LIST_HPP

#include <cstddef>

namespace citu {

// ============================================================================
// Custom Templated Dynamic Array Container (NodeList<T>)
// Used for ParseTreeNode and ASTNode child lists, parameter lists,
// array dimension lists, and index expression lists without STL vector wrappers.
// ============================================================================
template <typename T>
class NodeList {
private:
    T*     data_;
    size_t size_;
    size_t capacity_;

    void grow(size_t minCapacity) {
        size_t newCap = (capacity_ == 0) ? 4 : capacity_ * 2;
        while (newCap < minCapacity) {
            newCap *= 2;
        }
        T* newData = new T[newCap];
        for (size_t i = 0; i < size_; ++i) {
            newData[i] = data_[i];
        }
        delete[] data_;
        data_ = newData;
        capacity_ = newCap;
    }

public:
    NodeList() : data_(nullptr), size_(0), capacity_(0) {}

    ~NodeList() {
        delete[] data_;
    }

    NodeList(const NodeList& other) : data_(nullptr), size_(0), capacity_(0) {
        if (other.size_ > 0) {
            grow(other.size_);
            for (size_t i = 0; i < other.size_; ++i) {
                data_[i] = other.data_[i];
            }
            size_ = other.size_;
        }
    }

    NodeList& operator=(const NodeList& other) {
        if (this != &other) {
            delete[] data_;
            data_ = nullptr;
            size_ = 0;
            capacity_ = 0;
            if (other.size_ > 0) {
                grow(other.size_);
                for (size_t i = 0; i < other.size_; ++i) {
                    data_[i] = other.data_[i];
                }
                size_ = other.size_;
            }
        }
        return *this;
    }

    NodeList(NodeList&& other) noexcept
        : data_(other.data_), size_(other.size_), capacity_(other.capacity_) {
        other.data_ = nullptr;
        other.size_ = 0;
        other.capacity_ = 0;
    }

    NodeList& operator=(NodeList&& other) noexcept {
        if (this != &other) {
            delete[] data_;
            data_ = other.data_;
            size_ = other.size_;
            capacity_ = other.capacity_;
            other.data_ = nullptr;
            other.size_ = 0;
            other.capacity_ = 0;
        }
        return *this;
    }

    void push_back(const T& item) {
        if (size_ + 1 > capacity_) {
            grow(size_ + 1);
        }
        data_[size_++] = item;
    }

    void pop_back() {
        if (size_ > 0) {
            --size_;
        }
    }

    void clear() {
        size_ = 0;
    }

    size_t size() const { return size_; }
    size_t capacity() const { return capacity_; }
    bool empty() const { return size_ == 0; }

    T& operator[](size_t index) { return data_[index]; }
    const T& operator[](size_t index) const { return data_[index]; }

    T& back() { return data_[size_ - 1]; }
    const T& back() const { return data_[size_ - 1]; }

    T* begin() { return data_; }
    T* end() { return data_ + size_; }
    const T* begin() const { return data_; }
    const T* end() const { return data_ + size_; }
};

// Helper to recursively delete all dynamically allocated elements in a pointer NodeList
template <typename PtrType>
inline void deleteAllNodes(NodeList<PtrType*>& list) {
    for (size_t i = 0; i < list.size(); ++i) {
        delete list[i];
    }
    list.clear();
}

} // namespace citu

#endif // CITU_NODE_LIST_HPP
