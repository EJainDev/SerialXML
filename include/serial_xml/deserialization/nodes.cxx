module;
#ifdef __clang__
#include <meta>
#endif

export module serial_xml:nodes;

import std;
import :annotations;
import :reflection;
import :validation;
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

template <class T>
inline constexpr bool direct_vector = false;

template <class T>
inline constexpr bool direct_vector<std::vector<T>> = !std::same_as<T, bool>;

// Restrict speculative reads to complete, unannotated data mappings. Limit
// specialization depth so recursive containers always use the general reader.
template <class T, int Depth = 0>
consteval bool direct_mapping() {
  if constexpr (Depth >= 8 || std::is_const_v<T> || std::is_volatile_v<T>)
    return false;
  else if constexpr (std::is_arithmetic_v<T> || std::same_as<T, std::string>)
    return true;
  else if constexpr (direct_vector<T>)
    return !direct_vector<typename T::value_type> &&
           direct_mapping<typename T::value_type, Depth + 1>();
  else if constexpr (std::is_class_v<T> && std::is_aggregate_v<T> && !std::formattable<T, char> &&
                     !std::ranges::range<T>) {
    constexpr auto ctx = std::meta::access_context::unprivileged();
    if (!std::meta::bases_of(^^T, ctx).empty() || !std::meta::annotations_of(^^T).empty())
      return false;
    for (auto m : std::meta::members_of(^^T, ctx))
      if (!std::meta::annotations_of(m).empty() ||
          (is_serializable_member(m) && !std::meta::is_nonstatic_data_member(m)))
        return false;
    template for (constexpr auto m :
                  std::define_static_array(std::meta::nonstatic_data_members_of(^^T, ctx))) {
      using Field = [:std::meta::type_of(m):];
      if (!std::meta::has_identifier(m) || std::meta::is_bit_field(m) ||
          !direct_mapping<Field, Depth + 1>())
        return false;
    }
    return true;
  } else
    return false;
}

// Only bind records whose complete layout is known. In particular, an
// unwrapped list must not select the same nodes as an ordinary child.
enum class record_kind { unsupported, scalar_fields, with_list };

template <class T, int Depth = 0>
consteval record_kind record_mapping() {
  using enum record_kind;
  if constexpr (Depth >= 8 || !std::is_class_v<T> || !std::is_aggregate_v<T> ||
                std::is_const_v<T> || std::is_volatile_v<T> || std::ranges::range<T> ||
                std::formattable<T, char> || !std::default_initializable<T>) {
    return unsupported;
  } else {
    constexpr auto ctx = std::meta::access_context::unprivileged();
    if (!std::meta::bases_of(^^T, ctx).empty()) return unsupported;
    for (auto m : std::meta::members_of(^^T, ctx))
      if (!std::meta::is_nonstatic_data_member(m) &&
          (is_serializable_member(m) || !std::meta::annotations_of(m).empty()))
        return unsupported;
    static constexpr auto members =
        std::define_static_array(std::meta::nonstatic_data_members_of(^^T, ctx));
    if (members.empty()) return unsupported;
    auto kind = scalar_fields;
    bool content = false;
    template for (constexpr auto m : members) {
      if (!std::meta::has_identifier(m) || std::meta::is_bit_field(m)) return unsupported;
      using V = [:std::meta::type_of(m):];
      constexpr auto a = get_annotations<m>();
      constexpr auto count = std::meta::annotations_of(m).size();
      if constexpr (direct_vector<V>) {
        using Item = typename V::value_type;
        if constexpr (count != 2 || !a.is_raw || !a.iter_names.first || !a.is_unpack ||
                      !std::move_constructible<Item> ||
                      record_mapping<Item, Depth + 1>() != scalar_fields)
          return unsupported;
        else {
          if (m != members.back() || !xml_name(a.iter_names.first)) return unsupported;
          for (auto other : members)
            if (other != m && std::meta::identifier_of(other) == a.iter_names.first)
              return unsupported;
          kind = with_list;
        }
      } else if constexpr (count != 0) {
        if constexpr (count != 1 || !std::same_as<V, std::string>) return unsupported;
        if (content) return unsupported;
        if (!a.is_attribute) {
          if (m != members.back() ||
              !annotation_is(std::meta::type_of(std::meta::annotations_of(m).front()),
                             ^^decltype(serial_xml::text_content)))
            return unsupported;
          content = true;
        }
      } else {
        content = true;
        if constexpr (!std::same_as<V, std::string> && !std::same_as<V, int>) {
          constexpr auto nested = record_mapping<V, Depth + 1>();
          if (nested == unsupported || !a.is_unpack) return unsupported;
          if (nested == with_list) kind = with_list;
        }
      }
    }
    return kind;
  }
}
}  // namespace detail
}  // namespace serial_xml
