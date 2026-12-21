export module serial_xml:nodes;

import std;
import :errors;

namespace serial_xml {
namespace detail {
// Text and names borrow the input or the reader's arena, which outlives reconstruction.
struct xml_text {
  std::string_view value;
  bool cdata = false;
};
// A direct bump allocator avoids virtual allocation calls for the parser's small records.
class xml_arena final : public std::pmr::memory_resource {
  alignas(std::max_align_t) std::array<std::byte, 8192> storage_;
  std::size_t used_ = 0;
  std::pmr::monotonic_buffer_resource overflow_;

  void* do_allocate(std::size_t size, std::size_t alignment) override {
    return allocate_record(size, alignment);
  }
  void do_deallocate(void*, std::size_t, std::size_t) override {}
  bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override {
    return this == &other;
  }

 public:
  void* allocate_record(std::size_t size, std::size_t alignment) {
    if (alignment <= alignof(std::max_align_t)) {
      auto offset = (used_ + alignment - 1) & ~(alignment - 1);
      if (offset <= storage_.size() && size <= storage_.size() - offset) {
        used_ = offset + size;
        return storage_.data() + offset;
      }
    }
    return overflow_.allocate(size, alignment);
  }
};

// Append-only arena storage keeps parsed nodes stable without reallocating or moving siblings.
// Its elements contain only borrowed views and other arena lists; the reader owns all storage.
template <typename T>
class xml_list {
  struct link {
    link* next = nullptr;
    T value;
    template <typename... Args>
    explicit link(Args&&... args) : value(std::forward<Args>(args)...) {}
  };
  link* first_ = nullptr;
  link* last_ = nullptr;

 public:
  struct iterator {
    using value_type = T;
    using difference_type = std::ptrdiff_t;
    using iterator_category = std::forward_iterator_tag;
    link* current = nullptr;
    const T& operator*() const { return current->value; }
    const T* operator->() const { return &current->value; }
    iterator& operator++() {
      current = current->next;
      return *this;
    }
    iterator operator++(int) {
      auto old = *this;
      ++*this;
      return old;
    }
    bool operator==(const iterator&) const = default;
  };
  iterator begin() const { return {first_}; }
  iterator end() const { return {}; }
  bool empty() const { return first_ == nullptr; }
  std::size_t size() const { return std::distance(begin(), end()); }
  const T& front() const { return first_->value; }
  template <typename... Args>
  T& emplace_back(xml_arena* resource, Args&&... args) {
    static_assert(std::is_trivially_destructible_v<T>);
    auto* item = std::construct_at(
        static_cast<link*>(resource->allocate_record(sizeof(link), alignof(link))),
        std::forward<Args>(args)...);
    if (last_)
      last_->next = item;
    else
      first_ = item;
    last_ = item;
    return item->value;
  }
  void push_back(xml_arena* resource, const T& value) { emplace_back(resource, value); }
};
struct xml_node {
  std::string_view name;
  xml_arena* resource;
  xml_list<std::pair<std::string_view, std::string_view>> attributes;
  xml_list<xml_node> children;
  xml_list<xml_text> text;

  explicit xml_node(xml_arena* arena) : resource(arena) {}
};
}  // namespace detail
}  // namespace serial_xml
