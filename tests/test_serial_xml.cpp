import std;
import annotest;
import serial_xml;

std::string clean_to_xml(auto obj) { return serial_xml::to_xml(obj, false); }

template <typename T>
struct CustomList {
  T data[16];
  std::size_t sz = 0;

  constexpr CustomList() = default;
  constexpr CustomList(std::initializer_list<T> init) {
    for (auto v : init) {
      if (sz < 16) data[sz++] = v;
    }
  }

  using iterator = const T*;
  using const_iterator = const T*;
  using value_type = T;
  using size_type = std::size_t;

  constexpr iterator begin() const { return data; }
  constexpr iterator end() const { return data + sz; }
  constexpr const_iterator cbegin() const { return data; }
  constexpr const_iterator cend() const { return data + sz; }

  constexpr size_type size() const { return sz; }
  constexpr bool empty() const { return sz == 0; }

  constexpr const T& operator[](std::size_t i) const { return data[i]; }
};

struct NoUnpackInner {
  int x;
};

template <>
struct std::formatter<NoUnpackInner> : std::formatter<std::string> {
  template <typename FormatContext>
  auto format(const NoUnpackInner& value, FormatContext& ctx) const {
    return std::formatter<std::string>::format(std::to_string(value.x), ctx);
  }
};

std::string format_with_prefix(const auto& value) { return "custom-" + std::to_string(value); }

std::string surround_string(const std::string& value) { return "[" + value + "]"; }

struct CustomFormatInner {
  int ignored;
};

std::string format_inner(const CustomFormatInner&) { return "formatted"; }

struct IgnoreTemplatedFunction {
  template <typename T>
  int x() const {
    return 3;
  }
};

class mock_vector {
 public:
  [[= serial_xml::attribute]] std::size_t size() const { return 0; }
};

struct DeserializationLeaf {
  int value;
  bool operator==(const DeserializationLeaf&) const = default;
};

template <>
DeserializationLeaf serial_xml::from_string<DeserializationLeaf>(std::string_view text) {
  return {serial_xml::from_string<int>(text)};
}

std::string format_deserialization_leaf(const DeserializationLeaf& leaf) {
  return std::to_string(leaf.value);
}

class SetterRecord {
 public:
  int value() const { return value_; }
  void value(int input) { value_ = input; }
  std::string get_title() const { return title_; }
  void set_title(std::string input) { title_ = std::move(input); }
  int getCount() const { return count_; }
  void setCount(int input) { count_ = input; }
  int read_only() const { return 77; }

 private:
  int value_ = 0;
  std::string title_;
  int count_ = 0;
};

class IndependentSetters {
 public:
  [[ = serial_xml::setter, = serial_xml::attribute,
     = serial_xml::name{"id"} ]] void load_id(int value) {
    id_ = value;
  }
  [[= serial_xml::setter]] void set_title(const std::string& value) { title_ = value; }
  [[ = serial_xml::setter, = serial_xml::optional ]] void setCount(int value) { count_ = value; }
  [[= serial_xml::skip]] int id() const { return id_; }
  [[= serial_xml::skip]] std::string title() const { return title_; }
  [[= serial_xml::skip]] int count() const { return count_; }

 private:
  int id_ = 0;
  std::string title_;
  int count_ = 5;
};

std::string invalid_xml_formatter(const std::string&) { return std::string(1, '\x01'); }

using namespace annotest;

struct[[= suite{}]] Serialization {
  [[= test{}]] void ReusesOutputAcrossDocuments() {
    struct BufferRecord {
      std::string text;
      std::vector<int> values;
    };
    std::string xml;
    xml.reserve(1024);
    const auto capacity = xml.capacity();
    serial_xml::to_xml_into(xml, BufferRecord{"a&b", {1, 2}}, false, "row");
    expect_equal(
        "<row><text>a&amp;b</text><values><element>1</element>"
        "<element>2</element></values></row>",
        xml);
    serial_xml::to_xml_into(xml, BufferRecord{"ok", {}}, false);
    expect_equal("<BufferRecord><text>ok</text><values/></BufferRecord>", xml);
    expect_equal(capacity, xml.capacity());
  }
};

struct[[= suite{}]] Deserialization {
  [[= test{}]] void KeepsDecodedStringsAcrossItems() {
    struct DecodedStrings {
      std::vector<std::string> values;
    };
    const DecodedStrings input{{std::string(128, '&'), "plain", "a<b", "c\rd"}};
    expect_equal(input.values,
                 serial_xml::from_xml<DecodedStrings>(serial_xml::to_xml(input)).values);
  }

  [[= test{}]] void ReusesExistingStringAndVectorStorage() {
    struct ReusableFields {
      std::string text;
      std::vector<int> values;
    };
    ReusableFields output;
    output.text.reserve(512);
    output.values.reserve(128);
    const auto* text = output.text.data();
    const auto* values = output.values.data();
    for (int count : {64, 3, 96}) {
      ReusableFields input{std::string(count, '&') + "\r<尾>", std::vector<int>(count, -42)};
      serial_xml::from_xml(output, serial_xml::to_xml(input));
      expect_equal(input.text, output.text);
      expect_equal(input.values, output.values);
      expect_equal(text, output.text.data());
      expect_equal(values, output.values.data());
    }
  }

  [[= test{}]] void ValidatesWholeDocumentBeforeReusingFields() {
    struct ValidatedRecord {
      int id;
      std::string text;
    };
    ValidatedRecord output{7, "unchanged"};
    for (auto xml : {"<ValidatedRecord><id>8</id><text>good</text></ValidatedRecord>extra",
                     "<ValidatedRecord><id>8</id><text>&amp;&#xD800;</text></ValidatedRecord>",
                     "<ValidatedRecord><id>8</id><text>bad]]></text></ValidatedRecord>"}) {
      expect_throws<serial_xml::deserialization_error>([&] { serial_xml::from_xml(output, xml); });
      expect_equal(7, output.id);
      expect_equal("unchanged", output.text);
    }
  }

  [[= test{}]] void WideObjectPreservesAssignmentOrder() {
    struct Wide {
      int a, b, c, d, e, f, g;
      [[= serial_xml::name{"last"}]] int h;
    };
    std::string xml =
        "<Wide><last>8</last><extra/><b>2</b><c>3</c><d>4</d>"
        "<e>5</e><f>6</f><g>7</g><a>1</a>";
    auto value = serial_xml::from_xml<Wide>(xml + "</Wide>");
    expect_equal(1, value.a);
    expect_equal(8, value.h);
    Wide partial{};
    expect_throws<serial_xml::deserialization_error>(
        [&] { serial_xml::from_xml(partial, xml + "<b>9</b></Wide>"); });
    expect_equal(1, partial.a);
    expect_equal(0, partial.b);
    expect_throws<serial_xml::deserialization_error>(
        [&] { serial_xml::from_xml<Wide>("<Wide/>"); });
  }

  [[= test{}]] void OrderedAggregateAndGeneralReaderAgree() {
    struct Point {
      int x, y;
    };
    struct Label {
      Point point;
      std::string text;
    };
    const Label input{{1, 2}, "A&B"};
    const auto xml = serial_xml::to_xml(input);
    auto parsed = serial_xml::from_xml<Label>(xml);
    expect_equal(2, parsed.point.y);
    expect_equal("A&B", parsed.text);
    auto reordered = serial_xml::from_xml<Label>(
        "<Label><point><x>1</x><y>2</y></point><ignored/><text>A&amp;B</text></Label>");
    expect_equal(clean_to_xml(input), clean_to_xml(reordered));
    expect_throws<serial_xml::deserialization_error>(
        [&] { serial_xml::from_xml<Point>("<Point><x>1</x><y>bad</y></Point>"); });
    expect_throws<serial_xml::deserialization_error>(
        [&] { serial_xml::from_xml<Point>("<Point><x>1</x><y>2</y></Point>junk"); });
  }

  [[= test{}]] void OrderedVectorFallbackReplacesPartialItems() {
    struct List {
      std::vector<int> items{99};
    };
    const List input{{1, 2, 3}};
    expect_equal(input.items, serial_xml::from_xml<List>(clean_to_xml(input)).items);
    expect_equal((std::vector<int>{1, 2}),
                 serial_xml::from_xml<List>(
                     "<List><items><element>1</element> <element>2</element></items></List>")
                     .items);
    expect_true(serial_xml::from_xml<List>("<List><items/></List>").items.empty());
    expect_throws<serial_xml::deserialization_error>(
        [&] { serial_xml::from_xml<List>("<List><items><bad/></items></List>"); });
  }
};

struct[[= suite{}]] Naming {
  [[= test{}]] void EmptyWithName() {
    struct[[= serial_xml::name{"MyStruct"}]] EmptyName {};
    EmptyName obj;

    assert_equal("<MyStruct/>", clean_to_xml(obj));
  }

  [[= test{}]] void NamedAttribute() {
    struct NamedAttribute {
      [[ = serial_xml::name{"MyAttribute"}, = serial_xml::attribute ]] int x;
    };
    NamedAttribute obj{4};

    assert_equal("<NamedAttribute MyAttribute=\"4\"/>", clean_to_xml(obj));
  }

  [[= test{}]] void NamedChild() {
    struct NamedChild {
      [[= serial_xml::name{"MyChild"}]] int x;
    };
    NamedChild obj{4};

    assert_equal("<NamedChild><MyChild>4</MyChild></NamedChild>", clean_to_xml(obj));
  }

  [[= test{}]] void NamedAttributeAndChild() {
    struct NamedAttributeAndChild {
      [[ = serial_xml::name{"MyAttribute"}, = serial_xml::attribute ]] int x;
      [[= serial_xml::name{"MyChild"}]] int y;
    };
    NamedAttributeAndChild obj{4, 5};

    assert_equal(
        "<NamedAttributeAndChild MyAttribute=\"4\"><MyChild>5</MyChild></"
        "NamedAttributeAndChild>",
        clean_to_xml(obj));
  }

  [[= test{}]] void AllNamed() {
    struct[[= serial_xml::name{"MyStruct"}]] AllNamed {
      [[ = serial_xml::name{"MyAttribute"}, = serial_xml::attribute ]] int x;
      [[= serial_xml::name{"MyChild"}]] int y;
    };
    AllNamed obj{4, 5};

    assert_equal("<MyStruct MyAttribute=\"4\"><MyChild>5</MyChild></MyStruct>", clean_to_xml(obj));
  }

  [[= test{}]] void FixedName() {
    struct FixedName {};

    assert_equal("<FixedName/>", serial_xml::to_xml(FixedName{}, false, "FixedName"));
  }

  [[= test{}]] void SkipNamedAttribute() {
    struct SkipNamedAttribute {
      [[ = serial_xml::name{"MyAttribute"}, = serial_xml::attribute, = serial_xml::skip ]] int x;
    };
    SkipNamedAttribute obj{4};

    assert_equal("<SkipNamedAttribute/>", clean_to_xml(obj));
  }

  [[= test{}]] void SkipNamedChild() {
    struct SkipNamedChild {
      [[ = serial_xml::name{"MyChild"}, = serial_xml::skip ]] int x;
    };
    SkipNamedChild obj{4};

    assert_equal("<SkipNamedChild/>", clean_to_xml(obj));
  }

  [[= test{}]] void NamedStructChild() {
    struct NamedStructChildInner {
      [[= serial_xml::name{"MyChild"}]] int x;
    };

    struct NamedStructChildOuter {
      NamedStructChildInner inner;
    };
    NamedStructChildOuter obj{{4}};

    assert_equal(
        "<NamedStructChildOuter><inner><MyChild>4</MyChild></inner></"
        "NamedStructChildOuter>",
        clean_to_xml(obj));
  }

  [[= test{}]] void ValidatesRuntimeRootOverrides() {
    struct RuntimeRootRecord {
      int value;
    };
    for (const auto& invalid : {"1bad", "bad name", "-bad", ".bad", "bad<", "\xC0\xAF"}) {
      expect_throws<std::invalid_argument>(
          [&] { serial_xml::to_xml(RuntimeRootRecord{}, false, invalid); });
      expect_throws<std::invalid_argument>([&] {
        serial_xml::from_xml<RuntimeRootRecord>(
            "<RuntimeRootRecord><value>0</value></RuntimeRootRecord>", invalid);
      });
    }
    for (const auto& valid : {"_record", "ns:record", "é", "xml_record", "record-1.0"}) {
      const auto xml = serial_xml::to_xml(RuntimeRootRecord{7}, false, valid);
      expect_equal(7, serial_xml::from_xml<RuntimeRootRecord>(xml, valid).value);
    }
  }

  [[= test{}]] void SupportsUnicodeAndPrefixedAnnotations() {
    struct[[= serial_xml::name{"ns:记录"}]] UnicodeNameRecord {
      [[ = serial_xml::attribute, = serial_xml::name{"_é"} ]] int value;
      [[= serial_xml::iter{"子", "ns:items"}]] std::vector<int> items;
    };
    const auto xml = clean_to_xml(UnicodeNameRecord{3, {4}});
    expect_equal("<ns:记录 _é=\"3\"><ns:items><子>4</子></ns:items></ns:记录>", xml);
    expect_equal(std::vector<int>{4}, serial_xml::from_xml<UnicodeNameRecord>(xml).items);
  }
};

struct[[= suite{}]] Attributes {
  [[= test{}]] void Single() {
    struct SingleAttribute {
      [[= serial_xml::attribute]] int x;
    };
    SingleAttribute obj{4};

    assert_equal("<SingleAttribute x=\"4\"/>", clean_to_xml(obj));
  }

  [[= test{}]] void Multiple() {
    struct MultipleAttributes {
      [[= serial_xml::attribute]] int x;
      [[= serial_xml::attribute]] int y;
    };
    MultipleAttributes obj{4, 5};

    assert_equal("<MultipleAttributes x=\"4\" y=\"5\"/>", clean_to_xml(obj));
  }

  [[= test{}]] void Skip() {
    struct SkipAttribute {
      [[ = serial_xml::attribute, = serial_xml::skip ]] int x;
    };
    SkipAttribute obj{4};

    assert_equal("<SkipAttribute/>", clean_to_xml(obj));
  }

  [[= test{}]] void AttributeAndChild() {
    struct AttributeAndChild {
      [[= serial_xml::attribute]] int x;
      int y;
    };
    AttributeAndChild obj{4, 5};

    assert_equal("<AttributeAndChild x=\"4\"><y>5</y></AttributeAndChild>", clean_to_xml(obj));
  }

  [[= test{}]] void AttributeAndSkipChild() {
    struct AttributeAndSkipChild {
      [[= serial_xml::attribute]] int x;
      [[= serial_xml::skip]] int y;
    };
    AttributeAndSkipChild obj{4, 5};

    assert_equal("<AttributeAndSkipChild x=\"4\"/>", clean_to_xml(obj));
  }

  [[= test{}]] void NestedAttribute() {
    struct NestedAttributeInner {
      [[= serial_xml::attribute]] int x;
    };

    struct NestedAttributeOuter {
      NestedAttributeInner inner;
    };
    NestedAttributeOuter obj{{4}};

    assert_equal("<NestedAttributeOuter><inner x=\"4\"/></NestedAttributeOuter>",
                 clean_to_xml(obj));
  }
};

struct[[= suite{}]] STL {
  [[= test{}]] void Vector() {
    struct Vector {
      std::vector<int> values;
    };
    Vector obj{{1, 2, 3}};
    assert_equal(
        "<Vector><values><element>1</element><element>2</"
        "element><element>3</element>"
        "</values></Vector>",
        clean_to_xml(obj));
  }

  [[= test{}]] void EmptyVector() {
    struct EmptyVector {
      std::vector<int> values;
    };
    EmptyVector obj{{}};
    assert_equal("<EmptyVector><values/></EmptyVector>", clean_to_xml(obj));
  }

  [[= test{}]] void ExcludeOnEmpty() {
    struct ExcludeOnEmpty {
      [[= serial_xml::exclude_on_empty]] std::vector<int> values;
    };
    ExcludeOnEmpty obj{{}};
    assert_equal("<ExcludeOnEmpty/>", clean_to_xml(obj));
  }

  [[= test{}]] void Optional() {
    struct Optional {
      std::optional<int> value;
    };
    Optional obj{{42}};
    assert_equal("<Optional><value>42</value></Optional>", clean_to_xml(obj));

    Optional obj2{std::nullopt};
    assert_equal("<Optional/>", clean_to_xml(obj2));
  }

  [[= test{}]] void NoIter() {
    struct NoIter {
      [[= serial_xml::no_iter]] std::vector<int> values;
    };
    NoIter obj{{1, 2, 3}};
    assert_equal("<NoIter><values>[1, 2, 3]</values></NoIter>", clean_to_xml(obj));
  }

  [[= test{}]] void NestedVector() {
    struct NestedVector {
      std::vector<std::vector<int>> values;
    };
    NestedVector obj{{{1, 2}, {3, 4}}};
    assert_equal(
        "<NestedVector><values><element>[1, 2]</element><element>[3, "
        "4]</element></values></NestedVector>",
        clean_to_xml(obj));
  }

  [[= test{}]] void RawIter() {
    struct STLRawIter {
      [[= serial_xml::raw]] std::vector<int> values;
    };

    STLRawIter obj{{1, 2, 3}};
    assert_equal(
        "<STLRawIter><element>1</element><element>2</element><element>3</element></STLRawIter>",
        clean_to_xml(obj));
  }

  [[= test{}]] void OptionalAttribute() {
    struct OptionalAttribute {
      [[= serial_xml::attribute]] std::optional<int> value;
    };
    OptionalAttribute obj{{42}};
    assert_equal("<OptionalAttribute value=\"42\"/>", clean_to_xml(obj));

    OptionalAttribute obj2{std::nullopt};
    assert_equal("<OptionalAttribute/>", clean_to_xml(obj2));
  }
};

struct[[= suite{}]] Children {
  [[= test{}]] void Single() {
    struct SingleChild {
      int x;
    };
    SingleChild obj{42};
    assert_equal("<SingleChild><x>42</x></SingleChild>", clean_to_xml(obj));
  }

  [[= test{}]] void Multiple() {
    struct MultipleChildren {
      int x;
      int y;
    };
    MultipleChildren obj{42, 100};
    assert_equal("<MultipleChildren><x>42</x><y>100</y></MultipleChildren>", clean_to_xml(obj));
  }

  [[= test{}]] void Skip() {
    struct SkipChild {
      [[= serial_xml::skip]] int x;
    };
    SkipChild obj{42};
    assert_equal("<SkipChild/>", clean_to_xml(obj));
  }

  [[= test{}]] void ChildAndSkip() {
    struct ChildAndSkip {
      int x;
      [[= serial_xml::skip]] int y;
    };
    ChildAndSkip obj{42, 100};
    assert_equal("<ChildAndSkip><x>42</x></ChildAndSkip>", clean_to_xml(obj));
  }

  [[= test{}]] void Nested() {
    struct NestedChildInner {
      int x;
    };
    struct NestedChildOuter {
      NestedChildInner inner;
    };
    NestedChildOuter obj{{42}};
    assert_equal("<NestedChildOuter><inner><x>42</x></inner></NestedChildOuter>",
                 clean_to_xml(obj));
  }
};

struct[[= suite{}]] Nesting {
  [[= test{}]] void Children() {
    struct NestedChildrenInner {
      int x;
      int y;
    };
    struct NestedChildrenOuter {
      NestedChildrenInner inner;
    };
    NestedChildrenOuter obj{{42, 100}};
    assert_equal("<NestedChildrenOuter><inner><x>42</x><y>100</y></inner></NestedChildrenOuter>",
                 clean_to_xml(obj));
  }

  [[= test{}]] void Attributes() {
    struct NestedAttributesInner {
      [[= serial_xml::attribute]] int x;
      [[= serial_xml::attribute]] int y;
    };
    struct NestedAttributesOuter {
      NestedAttributesInner inner;
    };
    NestedAttributesOuter obj{{42, 100}};
    assert_equal("<NestedAttributesOuter><inner x=\"42\" y=\"100\"/></NestedAttributesOuter>",
                 clean_to_xml(obj));
  }

  [[= test{}]] void AttributesAndChildren() {
    struct NestedAttributesAndChildrenInner {
      [[= serial_xml::attribute]] int x;
      int y;
    };
    struct NestedAttributesAndChildrenOuter {
      NestedAttributesAndChildrenInner inner;
    };
    NestedAttributesAndChildrenOuter obj{{42, 100}};
    assert_equal(
        "<NestedAttributesAndChildrenOuter><inner "
        "x=\"42\"><y>100</y></inner></NestedAttributesAndChildrenOuter>",
        clean_to_xml(obj));
  }

  [[= test{}]] void SkipInner() {
    struct SkipInner {
      [[= serial_xml::skip]] int x;
    };
    struct SkipOuter {
      SkipInner inner;
    };
    SkipOuter obj{{42}};
    assert_equal("<SkipOuter><inner/></SkipOuter>", clean_to_xml(obj));
  }

  [[= test{}]] void SkipNesting() {
    struct SkipNestingInner {
      int x;
    };
    struct SkipNestingOuter {
      [[= serial_xml::skip]] SkipNestingInner inner;
    };
    SkipNestingOuter obj{{42}};
    assert_equal("<SkipNestingOuter/>", clean_to_xml(obj));
  }
};

struct[[= suite{}]] Iteration {
  [[= test{}]] void CustomList() {
    struct Iter {
      [[= serial_xml::iter{"value", "values"}]] ::CustomList<int> values;
    };

    Iter obj{{1, 2, 3}};
    assert_equal(
        "<Iter><values><value>1</value><value>2</value><value>3</"
        "value></values></Iter>",
        clean_to_xml(obj));
  }

  [[= test{}]] void IterSTL() {
    struct IterSTL {
      [[= serial_xml::iter{"c_val", "container"}]] std::vector<int> values;
    };

    IterSTL obj{{1, 2, 3}};
    assert_equal(
        "<IterSTL><container><c_val>1</c_val><c_val>2</c_val><c_val>3</"
        "c_val></container></IterSTL>",
        clean_to_xml(obj));
  }

  [[= test{}]] void SingleCharIter() {
    struct SingleCharIter {
      [[= serial_xml::iter{"v", "vals"}]] std::vector<int> values;
    };

    SingleCharIter obj{{1, 2, 3}};
    assert_equal("<SingleCharIter><vals><v>1</v><v>2</v><v>3</v></vals></SingleCharIter>",
                 clean_to_xml(obj));
  }

  [[= test{}]] void StructInRange() {
    struct StructInRangeInner {
      int x;
    };
    struct StructInRangeOuter {
      [[= serial_xml::iter{"inner", "inners"}]] std::vector<StructInRangeInner> inners;
    };

    StructInRangeOuter obj{{{1}, {2}, {3}}};
    assert_equal(
        "<StructInRangeOuter><inners><inner><x>1</x></inner><inner><x>2</x></"
        "inner><inner><x>3</x></inner></"
        "inners></StructInRangeOuter>",
        clean_to_xml(obj));
  }

  [[= test{}]] void RawIter() {
    struct RawIter {
      [[ = serial_xml::raw, = serial_xml::iter{"value", "values"} ]] std::vector<int> values;
    };

    RawIter obj{{1, 2, 3}};
    assert_equal("<RawIter><value>1</value><value>2</value><value>3</value></RawIter>",
                 clean_to_xml(obj));
  }
};

struct[[= suite{}]] Basic {
  [[= test{}]] void EmptyStruct() {
    struct EmptyStruct {};
    EmptyStruct obj;

    std::string xml = serial_xml::to_xml(obj);
    assert_equal("<?xml version=\"1.0\" encoding=\"UTF-8\"?><EmptyStruct/>", xml);
  }

  [[= test{}]] void AttributesAndChildren() {
    struct AttributesAndChildren {
      [[= serial_xml::attribute]] int x;
      int y;
    };
    AttributesAndChildren obj{42, 100};
    assert_equal("<AttributesAndChildren x=\"42\"><y>100</y></AttributesAndChildren>",
                 clean_to_xml(obj));
  }

  [[= test{}]] void Raw() {
    struct Raw {
      [[= serial_xml::raw]] std::string text;
    };

    Raw obj{"text"};
    assert_equal("<Raw>text</Raw>", clean_to_xml(obj));
  }

  [[= test{}]] void CData() {
    struct CData {
      [[= serial_xml::cdata]] std::string text;
    };

    CData obj{"text<empty> & stuff"};
    assert_equal("<CData><![CDATA[text<empty> & stuff]]></CData>", clean_to_xml(obj));
  }
};

struct[[= suite{}]] Unpacking {
  [[= test{}]] void NoUnpack() {
    struct NoUnpackOuter {
      [[= serial_xml::no_unpack]] NoUnpackInner inner;
    };
    NoUnpackOuter obj{{42}};
    assert_equal("<NoUnpackOuter><inner>42</inner></NoUnpackOuter>", clean_to_xml(obj));
  }
};

struct[[= suite{}]] Escaping {
  [[= test{}]] void Child() {
    struct EscapeChild {
      std::string text;
    };

    EscapeChild obj{"<>&'\""};
    assert_equal("<EscapeChild><text>&lt;&gt;&amp;&apos;&quot;</text></EscapeChild>",
                 clean_to_xml(obj));
  }

  [[= test{}]] void ComplexChild() {
    struct EscapeComplexChild {
      std::string text;
      int number;
    };

    EscapeComplexChild obj{"Hi! <> My name is & Bob. ' And \" This", 42};
    assert_equal(
        "<EscapeComplexChild><text>Hi! &lt;&gt; My name "
        "is &amp; Bob. &apos; And &quot; This</"
        "text><number>42</number></EscapeComplexChild>",
        clean_to_xml(obj));
  }

  [[= test{}]] void Attribute() {
    struct EscapeAttribute {
      [[= serial_xml::attribute]] std::string text;
    };

    EscapeAttribute obj{"<>&'\""};
    assert_equal("<EscapeAttribute text=\"&lt;&gt;&amp;&apos;&quot;\"/>", clean_to_xml(obj));
  }

  [[= test{}]] void Raw() {
    struct EscapeRaw {
      [[= serial_xml::raw]] std::string text;
    };

    EscapeRaw obj{"<>&'\""};
    assert_equal("<EscapeRaw>&lt;&gt;&amp;&apos;&quot;</EscapeRaw>", clean_to_xml(obj));
  }

  [[= test{}]] void PreservesXmlWhitespace() {
    struct WhitespaceRecord {
      [[= serial_xml::attribute]] std::string attribute;
      std::string text;
      [[= serial_xml::raw]] std::string raw;
    };
    const WhitespaceRecord value{"a\t\n\r\r\nb", "a\r\nb\rc", "x\ry"};
    const auto xml = clean_to_xml(value);
    expect_equal(
        "<WhitespaceRecord attribute=\"a&#9;&#10;&#13;&#13;&#10;b\">"
        "<text>a&#13;\nb&#13;c</text>x&#13;y</WhitespaceRecord>",
        xml);
    auto parsed = serial_xml::from_xml<WhitespaceRecord>(xml);
    expect_equal(value.attribute, parsed.attribute);
    expect_equal(value.text, parsed.text);
    expect_equal(value.raw, parsed.raw);
  }

  [[= test{}]] void CdataSplitsTerminatorsAndCarriageReturns() {
    struct CdataRecord {
      [[= serial_xml::cdata]] std::string first;
      [[= serial_xml::cdata]] std::string second;
    };
    const CdataRecord value{"a]]>b\r\nc]]>\r", "second"};
    const auto xml = clean_to_xml(value);
    expect_equal(
        "<CdataRecord><![CDATA[a]]]]><![CDATA[>b]]>&#13;<![CDATA[\nc]]]]>"
        "<![CDATA[>]]>&#13;<![CDATA[]]><![CDATA[second]]></CdataRecord>",
        xml);
    auto parsed = serial_xml::from_xml<CdataRecord>(xml);
    expect_equal(value.first, parsed.first);
    expect_equal(value.second, parsed.second);
  }

  [[= test{}]] void RejectsInvalidCharactersAndUtf8() {
    struct Text {
      std::string value;
    };
    struct Attribute {
      [[= serial_xml::attribute]] std::string value;
    };
    struct Raw {
      [[= serial_xml::raw]] std::string value;
    };
    struct Cdata {
      [[= serial_xml::cdata]] std::string value;
    };
    for (const auto& invalid :
         {std::string("a\0b", 3), std::string("\x01"), std::string("\xC0\xAF"),
          std::string("\xED\xA0\x80"), std::string("\xF4\x90\x80\x80"), std::string("\xEF\xBF\xBE"),
          std::string("\xE2\x82")}) {
      expect_throws<std::invalid_argument>([&] { clean_to_xml(Text{invalid}); });
      expect_throws<std::invalid_argument>([&] { clean_to_xml(Attribute{invalid}); });
      expect_throws<std::invalid_argument>([&] { clean_to_xml(Raw{invalid}); });
      expect_throws<std::invalid_argument>([&] { clean_to_xml(Cdata{invalid}); });
    }
    const std::string unicode = "é😀\t\n";
    expect_equal(unicode, serial_xml::from_xml<Text>(clean_to_xml(Text{unicode})).value);
  }

  [[= test{}]] void WhitespaceAcrossSimdAndMaskBoundaries() {
    struct BoundaryWhitespace {
      [[= serial_xml::attribute]] std::string value;
    };
    for (std::size_t length : {15, 16, 31, 32, 63, 64, 65, 127, 128}) {
      std::string value(length, 'a');
      value += "\t\n\r";
      const auto xml = clean_to_xml(BoundaryWhitespace{value});
      expect_equal("<BoundaryWhitespace value=\"" + std::string(length, 'a') + "&#9;&#10;&#13;\"/>",
                   xml);
      expect_equal(value, serial_xml::from_xml<BoundaryWhitespace>(xml).value);
    }
  }

  [[= test{}]] void ValidatesCustomFormatterOutput() {
    struct InvalidFormattedText {
      [[= serial_xml::format{invalid_xml_formatter}]] std::string value;
    };
    expect_throws<std::invalid_argument>([&] { clean_to_xml(InvalidFormattedText{"valid"}); });
  }

  [[= test{}]] void ReusesScratchAcrossDifferentLengths() {
    struct Payload {
      std::string text;
    };
    for (auto n : {257, 1, 64, 65}) {
      std::string expected;
      for (int i = 0; i < n; ++i) expected += "&amp;";
      expect_equal("<Payload><text>" + expected + "</text></Payload>",
                   clean_to_xml(Payload{std::string(n, '&')}));
      expect_equal("<Payload><text>ok</text></Payload>", clean_to_xml(Payload{"ok"}));
    }
  }
};

struct[[= suite{}]] Formatting {
  [[= test{}]] void Attribute() {
    struct FormattedAttribute {
      [[ = serial_xml::attribute, = serial_xml::format{"03d"} ]] int x;
    };
    FormattedAttribute obj{42};

    assert_equal("<FormattedAttribute x=\"042\"/>", clean_to_xml(obj));
  }

  [[= test{}]] void Child() {
    struct FormattedChild {
      [[= serial_xml::format{"03d"}]] int x;
    };
    FormattedChild obj{42};

    assert_equal("<FormattedChild><x>042</x></FormattedChild>", clean_to_xml(obj));
  }

  [[= test{}]] void Raw() {
    struct FormattedRaw {
      [[ = serial_xml::raw, = serial_xml::format{"03d"} ]] int x;
    };
    FormattedRaw obj{42};

    assert_equal("<FormattedRaw>042</FormattedRaw>", clean_to_xml(obj));
  }

  [[= test{}]] void StringChild() {
    struct FormattedStringChild {
      [[= serial_xml::format{"*^12"}]] std::string text;
    };
    FormattedStringChild obj{"text"};

    assert_equal("<FormattedStringChild><text>****text****</text></FormattedStringChild>",
                 clean_to_xml(obj));
  }

  [[= test{}]] void CustomFunction() {
    struct CustomFormattedValues {
      [[ = serial_xml::attribute, = serial_xml::format{format_with_prefix<int>} ]] int attribute;
      [[= serial_xml::format{format_with_prefix<int>}]] int child;
      [[ = serial_xml::raw, = serial_xml::format{format_with_prefix<int>} ]] int raw;
    };
    CustomFormattedValues obj{1, 2, 3};

    assert_equal(
        "<CustomFormattedValues attribute=\"custom-1\"><child>custom-2</child>custom-3"
        "</CustomFormattedValues>",
        clean_to_xml(obj));
  }

  [[= test{}]] void CustomFunctionBypassesStringFastPath() {
    struct CustomFormattedString {
      [[= serial_xml::format{surround_string}]] std::string text;
    };
    CustomFormattedString obj{"text"};

    assert_equal("<CustomFormattedString><text>[text]</text></CustomFormattedString>",
                 clean_to_xml(obj));
  }

  [[= test{}]] void CustomFunctionPreventsUnpacking() {
    struct CustomFormattedOuter {
      [[= serial_xml::format{format_inner}]] CustomFormatInner inner;
    };
    CustomFormattedOuter obj{{42}};

    assert_equal("<CustomFormattedOuter><inner>formatted</inner></CustomFormattedOuter>",
                 clean_to_xml(obj));
  }
};

struct[[= suite{}]] Functions {
  [[= test{}]] void Basic() {
    struct BasicFunction {
      int x() const { return 3; }
    };
    BasicFunction obj;

    assert_equal("<BasicFunction><x>3</x></BasicFunction>", clean_to_xml(obj));
  }

  [[= test{}]] void RequiresConst() {
    struct ConstFunction {
      int x() { return 3; }
    };
    ConstFunction obj;

    assert_equal("<ConstFunction/>", clean_to_xml(obj));
  }

  [[= test{}]] void NoStaticFunc() {
    struct NoStaticFunction {
      static int x() { return 3; }
    };
    NoStaticFunction obj;

    assert_equal("<NoStaticFunction/>", clean_to_xml(obj));
  }

  [[= test{}]] void IgnoreParameterized() {
    struct IgnoreParameterizedFunction {
      int x(int a) const { return a; }
    };
    IgnoreParameterizedFunction obj;

    assert_equal("<IgnoreParameterizedFunction/>", clean_to_xml(obj));
  }

  [[= test{}]] void IgnoreTemplated() {
    IgnoreTemplatedFunction obj;

    assert_equal("<IgnoreTemplatedFunction/>", clean_to_xml(obj));
  }
};

struct[[= suite{}]] Mocking {
  [[= test{}]] void VectorGetterUsesActualObject() {
    const std::vector<int> values{10, 20, 30};
    assert_equal("<vector size=\"3\"/>", serial_xml::to_xml<mock_vector>(values, false));
    assert_equal("<vector size=\"0\"/>",
                 serial_xml::to_xml<mock_vector>(std::vector<std::string>{}, false));
    assert_equal("<?xml version=\"1.0\" encoding=\"UTF-8\"?><vector size=\"3\"/>",
                 serial_xml::to_xml<mock_vector>(values));
  }

  [[= test{}]] void FieldsUseMockAnnotationsAndOrder() {
    struct MockFieldsTarget {
      int a;
      int i;
      int ignored;
    };
    struct MockFields {
      [[ = serial_xml::attribute, = serial_xml::name{"second"} ]] int i;
      [[= serial_xml::name{"first"}]] int a;
      [[= serial_xml::skip]] int nonexistent;
    };
    // a and i collide in the eight-slot identifier table.
    assert_equal(
        "<MockFieldsTarget "
        "second=\"7\"><first>4</first></MockFieldsTarget>",
        serial_xml::to_xml<MockFields>(MockFieldsTarget{4, 7, 99}, false));
  }

  [[= test{}]] void GetterSelectsConstCallableOverload() {
    struct MockOverloadsTarget {
      int amount() { return 100; }
      int amount() const { return 8; }
      int amount(int) const { return 200; }
    };
    struct MockOverloads {
      [[= serial_xml::attribute]] int amount() const;
    };
    assert_equal("<MockOverloadsTarget amount=\"8\"/>",
                 serial_xml::to_xml<MockOverloads>(MockOverloadsTarget{}, false));
  }

  [[= test{}]] void TargetReturnTypeControlsSerialization() {
    struct MockRangeTarget {
      std::vector<int> values() const { return {2, 3}; }
    };
    struct MockRange {
      // The placeholder body and type never provide the serialized value.
      int values() const;
    };
    assert_equal(
        "<MockRangeTarget><values><element>2</element><element>3</"
        "element></values></MockRangeTarget>",
        serial_xml::to_xml<MockRange>(MockRangeTarget{}, false));
  }

  [[= test{}]] void FormatsAndNamesComeFromMock() {
    struct MockFormatTarget {
      [[= serial_xml::skip]] int value;
    };
    struct[[= serial_xml::name{"record"}]] MockFormat {
      MockFormat() = delete;
      [[ = serial_xml::format{"04"}, = serial_xml::name{"number"} ]] int value;
    };
    assert_equal("<record><number>0012</number></record>",
                 serial_xml::to_xml<MockFormat>(MockFormatTarget{12}, false));
    assert_equal("<override><number>0012</number></override>",
                 serial_xml::to_xml<MockFormat>(MockFormatTarget{12}, false, "override"));
  }

  [[= test{}]] void NestedValuesAndExplicitIteration() {
    struct Item {
      int value;
    };
    struct MockNestedTarget {
      Item child;
      std::vector<Item> items;
    };
    struct MockNested {
      int child;
      [[= serial_xml::iter{"item", "list"}]] int items;
    };
    assert_equal(
        "<MockNestedTarget><child><value>5</value></"
        "child><list><item><value>6</value></item>"
        "<item><value>7</value></item></list></MockNestedTarget>",
        serial_xml::to_xml<MockNested>(MockNestedTarget{{5}, {{6}, {7}}}, false));
  }

  [[= test{}]] void EmptySchemaDoesNotSerializeTargetMembers() {
    struct MockEmptyTarget {
      int value;
    };
    struct Empty {};
    assert_equal("<MockEmptyTarget/>", serial_xml::to_xml<Empty>(MockEmptyTarget{5}, false));
    assert_equal(
        "<MockEmptyTarget><value>5</value></"
        "MockEmptyTarget>",
        serial_xml::to_xml<MockEmptyTarget>(MockEmptyTarget{5}, false));
  }

  [[= test{}]] void GetterWithDefaultArgument() {
    struct MockDefaultTarget {
      int value(int offset = 2) const { return 5 + offset; }
    };
    struct MockDefault {
      int value() const;
    };
    assert_equal("<MockDefaultTarget><value>7</value></MockDefaultTarget>",
                 serial_xml::to_xml<MockDefault>(MockDefaultTarget{}, false));
  }
};

struct[[= suite{}]] FromString {
  [[= test{}]] void PrimitivesAndStrictValidation() {
    expect_equal(-42, serial_xml::from_string<int>(" -42 "));
    expect_equal(42u, serial_xml::from_string<unsigned>("42"));
    expect_that(serial_xml::from_string<double>("1.25e2"), ulp_near(125.0, 4));
    expect_true(serial_xml::from_string<bool>("true"));
    expect_true(serial_xml::from_string<bool>("1"));
    expect_false(serial_xml::from_string<bool>("false"));
    expect_false(serial_xml::from_string<bool>("0"));
    expect_equal('A', serial_xml::from_string<char>("65"));
    expect_equal("  hello  ", serial_xml::from_string<std::string>("  hello  "));
    for (auto bad : {"", "12tail", "9999999999999999999999", "--1"}) {
      expect_throws<serial_xml::deserialization_error>([&] { serial_xml::from_string<int>(bad); });
    }
    expect_throws<serial_xml::deserialization_error>(
        [&] { serial_xml::from_string<unsigned>("-1"); });
    expect_throws<serial_xml::deserialization_error>([&] { serial_xml::from_string<bool>("yes"); });
  }

  [[= test{}]] void ContainersAndCustomTypes() {
    using Nested = std::vector<std::vector<int>>;
    expect_equal((Nested{{1, 2}, {}, {3}}), serial_xml::from_string<Nested>("[[1, 2], [], [3]]"));
    using Strings = std::vector<std::string>;
    expect_equal((Strings{"a,b", "[x]", "a\"b", "\n"}),
                 serial_xml::from_string<Strings>("[\"a,b\", \"[x]\", \"a\\\"b\", \"\\n\"]"));
    using Array = std::array<int, 2>;
    expect_equal((Array{1, 2}), serial_xml::from_string<Array>("[1, 2]"));
    expect_throws<serial_xml::deserialization_error>(
        [&] { serial_xml::from_string<Array>("[1]"); });
    expect_equal((std::deque<int>{1, 2}), serial_xml::from_string<std::deque<int>>("[1, 2]"));
    expect_equal((std::list<int>{1, 2}), serial_xml::from_string<std::list<int>>("[1, 2]"));
    expect_equal((std::forward_list<int>{1, 2}),
                 serial_xml::from_string<std::forward_list<int>>("[1, 2]"));
    expect_equal((std::set<int>{1, 2}), serial_xml::from_string<std::set<int>>("{2, 1}"));
    using Map = std::map<std::string, std::vector<int>>;
    expect_equal((Map{{"a:b", {1, 2}}, {"z", {}}}),
                 serial_xml::from_string<Map>("{\"a:b\": [1, 2], \"z\": []}"));
    using Tuple = std::tuple<int, std::string, std::vector<int>>;
    expect_equal((Tuple{3, "hi", {4, 5}}), serial_xml::from_string<Tuple>("(3, \"hi\", [4, 5])"));
    expect_equal(7, serial_xml::from_string<std::optional<int>>("7"));
    auto values = serial_xml::from_string<std::valarray<int>>("[1, 2]");
    expect_equal(2u, values.size());
    expect_equal(2, values[1]);
    expect_equal(17, serial_xml::from_string<DeserializationLeaf>("17").value);
    for (auto bad : {"[1,]", "[1,,2]", "[1", "[(1]]", "[\"oops]"}) {
      expect_throws<serial_xml::deserialization_error>(
          [&] { serial_xml::from_string<std::vector<int>>(bad); });
    }
  }

  [[= test{}]] void CharacterRangesAndMalformedQuotes() {
    expect_equal((std::vector<char>{'a', '\n', '\''}),
                 serial_xml::from_string<std::vector<char>>("['a', '\\n', '\\\'']"));
    expect_throws<serial_xml::deserialization_error>(
        [&] { serial_xml::from_string<std::vector<std::string>>("[\"a\" \"b\"]"); });
    expect_throws<serial_xml::deserialization_error>(
        [&] { serial_xml::from_string<int>(std::string_view{}); });
  }

  [[= test{}]] void DebugUnicodeEscapes() {
    using Strings = std::vector<std::string>;
    expect_equal((Strings{std::string("\x01", 1), "😀"}),
                 serial_xml::from_string<Strings>("[\"\\u{1}\", \"\\u{1f600}\"]"));
    auto values = Strings{std::string("\x01", 1), "quote\" newline\n"};
    expect_equal(values, serial_xml::from_string<Strings>(std::format("{}", values)));
    for (auto input : {"[\"\\u{}\"]", "[\"\\u{D800}\"]", "[\"\\u{110000}\"]", "[\"\\u{1\"]"}) {
      expect_throws<serial_xml::deserialization_error>(
          [&] { serial_xml::from_string<Strings>(input); });
    }
  }
};

struct[[= suite{}]] FromXml {
  [[= test{}]] void OrderedRecordsAndReplay() {
    struct Entry {
      [[= serial_xml::attribute]] std::string key;
      [[= serial_xml::text_content]] std::string value;
      bool operator==(const Entry&) const = default;
    };
    struct Section {
      int count;
      [[ = serial_xml::raw, = serial_xml::iter{"e"} ]] std::vector<Entry> entries;
      bool operator==(const Section&) const = default;
    };
    struct Document {
      Section section;
      bool operator==(const Document&) const = default;
    };
    const Document expected{{2, {{"a & b", "a\nb&c<d>"}, {"b", " "}}}};
    const std::string first = "<e key=\"a\t&amp; b\">a\r\nb&amp;<![CDATA[c<d>]]></e>";
    auto read = [](const std::string& body) {
      return serial_xml::from_xml<Document>(
          "<?xml version=\"1.0\"?>\n<doc><section>" + body + "</section></doc>", "doc");
    };
    expect_equal(expected, read("<count>2</count>\n" + first + "<e key=\"b\"> </e>"));
    // A comment, single quotes or reordered fields need the tree reader.
    expect_equal(expected, read("<count>2</count>" + first + "<!--gap--><e key='b'> </e>"));
    expect_equal(expected, read(first + "<e key='b'> </e><count>2</count>"));
    expect_equal(Document{{0, {}}}, read("<count>0</count>"));
    for (auto bad : {"<e key=\"b\" key=\"c\"/>", "<e key=\"<\">x</e>", "<e key=\"b\">&bad;</e>",
                     "<e key=\"b\"><nested/></e>", "<e key=\"b\"><![CDATA[", "<count>3</count>"}) {
      expect_throws<serial_xml::deserialization_error>(
          [&] { read("<count>2</count>" + first + bad); });
    }
  }

  [[= test{}]] void RecordAttributesAndOverlappingNames() {
    struct Row {
      [[= serial_xml::attribute]] std::string id;
      [[= serial_xml::attribute]] std::string name;
      bool operator==(const Row&) const = default;
    };
    struct Rows {
      [[ = serial_xml::raw, = serial_xml::iter{"row"} ]] std::vector<Row> rows;
    };
    const std::vector<Row> expected{{"1", "A\nB"}, {"2", "C"}};
    auto ordered = serial_xml::from_xml<Rows>(
        "<Rows><row id=\"1\" name=\"A&#10;B\"/><row id=\"2\" name=\"C\"/></Rows>");
    expect_equal(expected, ordered.rows);
    auto reordered = serial_xml::from_xml<Rows>(
        "<Rows><row id=\"1\" name=\"A&#10;B\"/><row name=\"C\" id=\"2\"/></Rows>");
    expect_equal(expected, reordered.rows);
    struct Shared {
      Row row;
      [[ = serial_xml::raw, = serial_xml::iter{"row"} ]] std::vector<Row> rows;
    };
    auto shared = serial_xml::from_xml<Shared>("<Shared><row id=\"2\" name=\"C\"/></Shared>");
    expect_equal(1uz, shared.rows.size());
    expect_equal(shared.row, shared.rows.front());
  }

  [[= test{}]] void TextContentWithAttributes() {
    struct[[= serial_xml::name{"string"}]] Label {
      [[= serial_xml::attribute]] std::string name;
      [[= serial_xml::text_content]] std::string value;
    };
    auto label = serial_xml::from_xml<Label>(
        "<string name='title'>A &amp; <!--gap--><![CDATA[B < C]]>!</string>");
    expect_equal("title", label.name);
    expect_equal("A & B < C!", label.value);
    expect_equal("<string name=\"title\">A &amp; B &lt; C!</string>",
                 serial_xml::to_xml(label, false));
    serial_xml::from_xml(label, "<string name='blank'/>");
    expect_equal("", label.value);
    expect_throws<serial_xml::deserialization_error>(
        [&] { serial_xml::from_xml<Label>("<string name='bold'><b>x</b></string>"); });

    struct Legacy {
      [[= serial_xml::raw]] std::string ordinary;
      [[= serial_xml::cdata]] std::string section;
    };
    auto legacy = serial_xml::from_xml<Legacy>("<Legacy>a<![CDATA[b]]>c</Legacy>");
    expect_equal("ac", legacy.ordinary);
    expect_equal("b", legacy.section);
  }

  [[= test{}]] void NamedAttributesChildrenNestedAndSkipped() {
    struct NamedInputChild {
      int number;
    };
    struct[[= serial_xml::name{"record"}]] NamedInputRecord {
      [[ = serial_xml::attribute, = serial_xml::name{"id"} ]] int identifier;
      [[= serial_xml::name{"title"}]] std::string text;
      NamedInputChild child;
      [[= serial_xml::skip]] int skipped = 99;
      bool enabled;
      double fraction;
    };
    NamedInputRecord original{12, "<hello> & \"world\"", {7}, 88, true, 1.5};
    auto xml = serial_xml::to_xml(original);
    auto parsed = serial_xml::from_xml<NamedInputRecord>(xml);
    expect_equal(original.identifier, parsed.identifier);
    expect_equal(original.text, parsed.text);
    expect_equal(7, parsed.child.number);
    expect_equal(99, parsed.skipped);
    expect_true(parsed.enabled);
    expect_that(parsed.fraction, ulp_near(1.5, 4));
    expect_equal(xml, serial_xml::to_xml(parsed));
    expect_throws<serial_xml::deserialization_error>(
        [&] { serial_xml::from_xml<NamedInputRecord>("<wrong/>"); });
    expect_equal(12, serial_xml::from_xml<NamedInputRecord>(
                         serial_xml::to_xml(original, false, "fixed"), "fixed")
                         .identifier);
  }

  [[= test{}]] void RequiredAndOptionalMembers() {
    struct RequiredInputRecord {
      [[= serial_xml::attribute]] int id = 3;
      int count = 5;
      [[= serial_xml::optional]] std::string label = "default";
      std::optional<int> maybe = 9;
      [[= serial_xml::exclude_on_empty]] std::vector<int> values{10};
      [[= serial_xml::optional]] std::optional<int> retained = 55;
      [[ = serial_xml::optional, = serial_xml::exclude_on_empty ]] std::vector<int> kept{77};
    };
    auto value = serial_xml::from_xml<RequiredInputRecord>(
        "<RequiredInputRecord id='2'><count>0</count></RequiredInputRecord>");
    expect_equal(2, value.id);
    expect_equal(0, value.count);
    expect_equal("default", value.label);
    expect_false(value.maybe.has_value());
    expect_true(value.values.empty());
    expect_equal(55, value.retained);
    expect_equal((std::vector<int>{77}), value.kept);
    expect_throws<serial_xml::deserialization_error>([&] {
      serial_xml::from_xml<RequiredInputRecord>(
          "<RequiredInputRecord><count>1</count></RequiredInputRecord>");
    });
    expect_throws<serial_xml::deserialization_error>(
        [&] { serial_xml::from_xml<RequiredInputRecord>("<RequiredInputRecord id='1'/>"); });
    expect_throws<serial_xml::deserialization_error>([&] {
      serial_xml::from_xml<RequiredInputRecord>(
          "<RequiredInputRecord id='1'><count/></RequiredInputRecord>");
    });
    struct OptionalAttributeInput {
      [[ = serial_xml::attribute, = serial_xml::optional ]] int value = 42;
    };
    expect_equal(42,
                 serial_xml::from_xml<OptionalAttributeInput>("<OptionalAttributeInput/>").value);
  }

  [[= test{}]] void OwningRangesAndIteration() {
    struct RangeInputItem {
      int value;
    };
    struct RangeInputRecord {
      std::vector<int> vector;
      std::array<int, 2> array;
      std::deque<std::string> deque;
#if __has_include(<inplace_vector>)
      std::inplace_vector<int, 3> inplace;
#endif
      std::valarray<int> valarray;
      std::vector<RangeInputItem> objects;
      [[= serial_xml::iter{"item", "list"}]] std::list<int> list;
      [[= serial_xml::no_iter]] std::vector<int> formatted;
    };
    RangeInputRecord original{{1, 2}, {3, 4}, {"a", "b"},
#if __has_include(<inplace_vector>)
                              {5, 6},
#endif
                              {7, 8}, {{9}, {10}}, {11, 12}, {13, 14}};
    auto xml = serial_xml::to_xml(original, false);
    auto result = serial_xml::from_xml<RangeInputRecord>(xml);
    expect_equal(xml, serial_xml::to_xml(result, false));
    expect_equal(10, result.objects[1].value);
    struct ExplicitForwardInput {
      [[= serial_xml::iter{"item"}]] std::forward_list<int> values;
    };
    ExplicitForwardInput forward{{1, 2}};
    expect_equal(
        serial_xml::to_xml(forward, false),
        serial_xml::to_xml(serial_xml::from_xml<ExplicitForwardInput>(serial_xml::to_xml(forward)),
                           false));
    struct EmptyRangeInput {
      std::vector<int> values;
    };
    expect_true(
        serial_xml::from_xml<EmptyRangeInput>("<EmptyRangeInput><values/></EmptyRangeInput>")
            .values.empty());
    expect_throws<serial_xml::deserialization_error>(
        [&] { serial_xml::from_xml<EmptyRangeInput>("<EmptyRangeInput/>"); });
    expect_throws<serial_xml::deserialization_error>([&] {
      serial_xml::from_xml<EmptyRangeInput>(
          "<EmptyRangeInput><values><bad>1</bad></values></EmptyRangeInput>");
    });
    expect_throws<serial_xml::deserialization_error>([&] {
      serial_xml::from_xml<EmptyRangeInput>(
          "<EmptyRangeInput><values>1</values></EmptyRangeInput>");
    });
  }

  [[= test{}]] void IteratedMapsWithConstKeys() {
    struct MapInputRecord {
      [[= serial_xml::iter{"entry"}]] std::map<int, int> numbers;
      [[= serial_xml::iter{"entry"}]] std::map<std::string, int> strings;
    };
    MapInputRecord original{{{1, 2}, {3, 4}}, {{"a:b", 5}, {"hello world", 6}}};
    auto xml = serial_xml::to_xml(original, false);
    auto result = serial_xml::from_xml<MapInputRecord>(xml);
    expect_equal(original.numbers, result.numbers);
    expect_equal(original.strings, result.strings);
    expect_equal(xml, serial_xml::to_xml(result, false));
  }

  [[= test{}]] void RawAndCdata() {
    struct RawTextInput {
      int number;
      [[= serial_xml::raw]] std::string text;
    };
    RawTextInput raw{3, "<&hello>"};
    expect_equal(raw.text, serial_xml::from_xml<RawTextInput>(serial_xml::to_xml(raw)).text);
    struct CdataInput {
      [[= serial_xml::cdata]] std::string first;
      [[= serial_xml::cdata]] std::string second;
    };
    CdataInput data{"hello<&>", ""};
    auto parsed = serial_xml::from_xml<CdataInput>(serial_xml::to_xml(data));
    expect_equal(data.first, parsed.first);
    expect_equal(data.second, parsed.second);
    struct RawRangeInput {
      [[ = serial_xml::raw, = serial_xml::iter{"item"} ]] std::vector<int> values;
    };
    RawRangeInput range{{1, 2}};
    expect_equal(range.values,
                 serial_xml::from_xml<RawRangeInput>(serial_xml::to_xml(range)).values);
    expect_true(serial_xml::from_xml<RawRangeInput>("<RawRangeInput/>").values.empty());
  }

  [[= test{}]] void LeafConversionAndFormats() {
    struct LeafInputRecord {
      [[= serial_xml::format{format_deserialization_leaf}]] DeserializationLeaf leaf;
      [[= serial_xml::format{"04d"}]] int padded;
      [[= serial_xml::no_unpack]] DeserializationLeaf explicit_leaf;
    };
    auto result = serial_xml::from_xml<LeafInputRecord>(
        "<LeafInputRecord><leaf>7</leaf><padded>0012</padded><explicit_leaf>13</explicit_leaf></"
        "LeafInputRecord>");
    expect_equal(7, result.leaf.value);
    expect_equal(12, result.padded);
    expect_equal(13, result.explicit_leaf.value);
  }

  [[= test{}]] void EncapsulationWithAutomaticSetterMatching() {
    SetterRecord original;
    original.value(7);
    original.set_title("test");
    original.setCount(9);
    auto result = serial_xml::from_xml<SetterRecord>(serial_xml::to_xml(original));
    expect_equal(7, result.value());
    expect_equal("test", result.get_title());
    expect_equal(9, result.getCount());
    expect_equal(77, result.read_only());
  }

  [[= test{}]] void AutomaticSettersPreserveParameterCategories() {
    class ReferenceSetterInput {
     public:
      int number() const { return number_; }
      void set_number(int& value) { number_ = value; }
      std::string title() const { return title_; }
      void set_title(std::string&& value) { title_ = std::move(value); }
      std::string label() const { return label_; }
      void set_label(const std::string& value) { label_ = value; }

     private:
      int number_ = 0;
      std::string title_;
      std::string label_;
    };
    auto result = serial_xml::from_xml<ReferenceSetterInput>(
        "<ReferenceSetterInput><number>42</number><title>moved</title><label>copied</label>"
        "</ReferenceSetterInput>");
    expect_equal(42, result.number());
    expect_equal("moved", result.title());
    expect_equal("copied", result.label());
  }

  [[= test{}]] void AnnotatedAndMockSettersPreserveParameterCategories() {
    class AnnotatedReferenceInput {
     public:
      [[= serial_xml::setter]] void set_number(int& value) { number_ = value; }
      [[= serial_xml::setter]] void set_title(std::string&& value) { title_ = std::move(value); }
      [[= serial_xml::skip]] int number() const { return number_; }
      [[= serial_xml::skip]] std::string title() const { return title_; }

     private:
      int number_ = 0;
      std::string title_;
    };
    auto result = serial_xml::from_xml<AnnotatedReferenceInput>(
        "<AnnotatedReferenceInput><number>42</number><title>moved</title>"
        "</AnnotatedReferenceInput>");
    expect_equal(42, result.number());
    expect_equal("moved", result.title());
    struct[[= serial_xml::name{"record"}]] ReferenceSetterSchema {
      [[= serial_xml::setter]] void set_number(int);
      [[= serial_xml::setter]] void set_title(std::string);
    };
    auto mock_result = serial_xml::from_xml<AnnotatedReferenceInput, ReferenceSetterSchema>(
        "<record><number>7</number><title>mock</title></record>");
    expect_equal(7, mock_result.number());
    expect_equal("mock", mock_result.title());
  }

  [[= test{}]] void IndependentAnnotatedSetters() {
    auto value = serial_xml::from_xml<IndependentSetters>(
        "<IndependentSetters id='3'><title>hello</title></IndependentSetters>");
    expect_equal(3, value.id());
    expect_equal("hello", value.title());
    expect_equal(5, value.count());
    expect_throws<serial_xml::deserialization_error>(
        [&] { serial_xml::from_xml<IndependentSetters>("<IndependentSetters id='3'/>"); });
  }

  [[= test{}]] void AnnotatedSetterOverridesGetterAndSupportsMock() {
    class SetterMockTarget {
     public:
      int value() const { return value_; }
      void set_value(int value) {
        value_ = value;
        ++calls;
      }
      [[= serial_xml::skip]] int calls = 0;

     private:
      int value_ = 0;
    };
    struct[[= serial_xml::name{"record"}]] SetterMockSchema {
      int value() const;
      [[ = serial_xml::setter, = serial_xml::name{"number"} ]] void set_value(int);
    };
    auto result = serial_xml::from_xml<SetterMockTarget, SetterMockSchema>(
        "<record><number>42</number></record>");
    expect_equal(42, result.value());
    expect_equal(1, result.calls);
  }

  [[= test{}]] void MockFieldsAndInPlaceNonDefaultConstruction() {
    struct FieldMockTarget {
      explicit FieldMockTarget(int input) : value(input) {}
      int value;
      int other = 99;
    };
    struct[[= serial_xml::name{"record"}]] FieldMockSchema {
      [[ = serial_xml::attribute, = serial_xml::name{"number"} ]] int value;
      [[= serial_xml::skip]] int missing;
    };
    FieldMockTarget result{7};
    serial_xml::from_xml<FieldMockSchema>(result, "<record number='42'/>");
    expect_equal(42, result.value);
    expect_equal(99, result.other);
  }

  [[= test{}]] void EntitiesUnicodeCommentsAndCdataInScalar() {
    struct EntityTextInput {
      std::string value;
    };
    auto result = serial_xml::from_xml<EntityTextInput>(
        "\xEF\xBB\xBF<?xml version='1.0'?><!--before--><EntityTextInput><value>"
        "&lt;&gt;&amp;&quot;&apos;&#65;&#x1F600;<!--ignored--><![CDATA[<&>]]>"
        "</value></EntityTextInput><!--after-->");
    expect_equal("<>&\"'A😀<&>", result.value);
    expect_equal("line\nbreak",
                 serial_xml::from_xml<EntityTextInput>(
                     "<EntityTextInput><value>line\r\nbreak</value></EntityTextInput>")
                     .value);
    struct EntityNumberInput {
      int value;
    };
    expect_equal(42, serial_xml::from_xml<EntityNumberInput>(
                         "<EntityNumberInput>\n <value>\n 42\n </value>\n</EntityNumberInput>")
                         .value);
  }

  [[= test{}]] void RejectsMalformedXmlAndDuplicateMembers() {
    struct MalformedInputRecord {
      int value;
    };
    for (auto xml :
         {"",
          "<MalformedInputRecord>",
          "<MalformedInputRecord><value>1</value></Wrong>",
          "<MalformedInputRecord><value>1</valueExtra></MalformedInputRecord>",
          "<MalformedInputRecord><value>1</val></MalformedInputRecord>",
          "<MalformedInputRecord><value>1</value",
          "<MalformedInputRecord><value>1</value></MalformedInputRecord>junk",
          "<MalformedInputRecord/><MalformedInputRecord/>",
          "<MalformedInputRecord a='1' a='2'><value>1</value></MalformedInputRecord>",
          "<MalformedInputRecord a='<'><value>1</value></MalformedInputRecord>",
          "<MalformedInputRecord><value>&unknown;</value></MalformedInputRecord>",
          "<MalformedInputRecord><value>&#xD800;</value></MalformedInputRecord>",
          "<MalformedInputRecord><value>&#0;</value></MalformedInputRecord>",
          "<MalformedInputRecord><value>1</value><value>2</value></MalformedInputRecord>",
          "<MalformedInputRecord><value><nested/></value></MalformedInputRecord>",
          "<MalformedInputRecord><value><![CDATA[broken</value></MalformedInputRecord>",
          "<!DOCTYPE "
          "MalformedInputRecord><MalformedInputRecord><value>1</value></MalformedInputRecord>",
          "<MalformedInputRecord><!--bad--comment--><value>1</value></MalformedInputRecord>",
          "<MalformedInputRecord><value>]]></value></MalformedInputRecord>",
          "<MalformedInputRecord a='1'b='2'><value>1</value></MalformedInputRecord>"}) {
      expect_throws<serial_xml::deserialization_error>(
          [&] { serial_xml::from_xml<MalformedInputRecord>(xml); }, xml);
    }
    struct MalformedTextInput {
      std::string value;
    };
    for (std::string bad :
         {std::string("\xC0\x80"), std::string("\xED\xA0\x80"), std::string("\x01", 1)}) {
      expect_throws<serial_xml::deserialization_error>([&] {
        serial_xml::from_xml<MalformedTextInput>("<MalformedTextInput><value>" + bad +
                                                 "</value></MalformedTextInput>");
      });
    }
  }

  [[= test{}]] void OptionalValuesAndFormattedRangeItems() {
    struct OptionalInputChild {
      int value;
    };
    struct OptionalInputRecord {
      [[= serial_xml::attribute]] std::optional<int> id;
      std::optional<std::string> title;
      [[= serial_xml::unpack]] std::optional<OptionalInputChild> child;
      std::optional<int> number;
      std::optional<std::string> text;
      [[= serial_xml::format{format_deserialization_leaf}]] std::vector<DeserializationLeaf> leaves;
    };
    OptionalInputRecord original{7, "text", OptionalInputChild{9}, 11, "<&>", {{13}, {14}}};
    auto xml = serial_xml::to_xml(original);
    auto restored = serial_xml::from_xml<OptionalInputRecord>(xml);
    assert_true(restored.child.has_value());
    expect_equal(9, restored.child->value);
    expect_equal(original.leaves, restored.leaves);
    expect_equal(11, restored.number);
    expect_equal("<&>", restored.text);
    expect_equal(xml, serial_xml::to_xml(restored));
    auto empty = serial_xml::from_xml<OptionalInputRecord>(
        "<OptionalInputRecord><leaves/></OptionalInputRecord>");
    expect_false(empty.id);
    expect_false(empty.title);
    expect_false(empty.child);
    expect_false(empty.number);
    expect_false(empty.text);
    struct FormattedCdataNumberInput {
      [[ = serial_xml::cdata, = serial_xml::format{"04d"} ]] int value;
    };
    auto number_xml = serial_xml::to_xml(FormattedCdataNumberInput{16});
    expect_equal(16, serial_xml::from_xml<FormattedCdataNumberInput>(number_xml).value);
  }

  [[= test{}]] void NestedAndRangeSetters() {
    struct SetterInputChild {
      int value;
    };
    class SetterInputRecord {
     public:
      [[ = serial_xml::setter, = serial_xml::name{"child"} ]] void load(SetterInputChild value) {
        child = value;
      }
      [[ = serial_xml::setter,
         = serial_xml::iter{"entry", "list"} ]] void set_values(const std::vector<int>& value) {
        values = value;
      }
      [[= serial_xml::skip]] SetterInputChild child{};
      [[= serial_xml::skip]] std::vector<int> values;
    };
    auto value = serial_xml::from_xml<SetterInputRecord>(
        "<SetterInputRecord><child><value>7</value></child>"
        "<list><entry>8</entry><entry>9</entry></list></SetterInputRecord>");
    expect_equal(7, value.child.value);
    expect_equal((std::vector<int>{8, 9}), value.values);
    expect_equal("<SetterInputRecord/>", serial_xml::to_xml(value, false));
  }

  [[= test{}]] void ConstAnnotatedSetterAndReadonlyGetter() {
    class ConstSetterInput {
     public:
      [[= serial_xml::setter]] int set_value(int input = 0) const {
        value = input;
        return input;
      }
      std::vector<DeserializationLeaf> calculated() const { return {}; }
      [[= serial_xml::skip]] mutable int value = 0;
    };
    auto input = serial_xml::from_xml<ConstSetterInput>(
        "<ConstSetterInput><value>7</value></ConstSetterInput>");
    expect_equal(7, input.value);
    // Setter methods never participate in serialization, even when const and callable with no
    // arguments.
    expect_equal("<ConstSetterInput><calculated/></ConstSetterInput>",
                 serial_xml::to_xml(input, false));
  }

  [[= test{}]] void AutomaticForwardListAndContainerLimits() {
    struct ForwardListInput {
      std::forward_list<int> values;
    };
    ForwardListInput original{{1, 2, 3}};
    auto xml = serial_xml::to_xml(original);
    expect_equal(original.values, serial_xml::from_xml<ForwardListInput>(xml).values);
#if __has_include(<inplace_vector>)
    struct LimitedInput {
      std::inplace_vector<int, 1> values;
    };
    expect_throws<serial_xml::deserialization_error>([&] {
      serial_xml::from_xml<LimitedInput>(
          "<LimitedInput><values><element>1</element><element>2</element></values></LimitedInput>");
    });
#endif
    struct ArrayInput {
      std::array<int, 2> values;
    };
    expect_throws<serial_xml::deserialization_error>([&] {
      serial_xml::from_xml<ArrayInput>(
          "<ArrayInput><values><element>1</element></values></ArrayInput>");
    });
    expect_throws<serial_xml::deserialization_error>(
        [&] { serial_xml::from_xml<ArrayInput>("<ArrayInput><values/></ArrayInput>"); });
  }

  [[= test{}]] void DeclarationValidationAndDepthLimit() {
    struct DeclarationInput {};
    expect_no_throw([&] {
      serial_xml::from_xml<DeclarationInput>(
          "<?xml version='1.0' encoding='utf-8' standalone='yes'?><DeclarationInput/>");
    });
    for (auto declaration :
         {" <?xml version='1.0'?>", "<?xml?>", "<?XML version='1.0'?>", "<?xml version='1.1'?>",
          "<?xml garbage='1'?>", "<?xml version='1.0' version='1.0'?>",
          "<?xml version='1.0' encoding='UTF-16'?>", "<?xml version='1.0' standalone='maybe'?>",
          "<?xml version='1.0' encoding='UTF-8' standalone='yes' extra='no'?>"}) {
      expect_throws<serial_xml::deserialization_error>([&] {
        serial_xml::from_xml<DeclarationInput>(std::string(declaration) + "<DeclarationInput/>");
      });
    }
    std::string xml = "<DeclarationInput>";
    for (int i = 0; i < 256; ++i) xml += "<x>";
    for (int i = 0; i < 256; ++i) xml += "</x>";
    xml += "</DeclarationInput>";
    expect_throws<serial_xml::deserialization_error>(
        [&] { serial_xml::from_xml<DeclarationInput>(xml); });
  }

  [[= test{}]] void RawScalarAmbiguityAndAttributeNormalization() {
    struct AmbiguousRawInput {
      [[= serial_xml::raw]] std::string first;
      [[= serial_xml::raw]] std::string second;
    };
    expect_throws<serial_xml::deserialization_error>([&] {
      serial_xml::from_xml<AmbiguousRawInput>("<AmbiguousRawInput>ab</AmbiguousRawInput>");
    });
    struct NormalizedAttributeInput {
      [[= serial_xml::attribute]] std::string text;
    };
    auto result = serial_xml::from_xml<NormalizedAttributeInput>(
        "<NormalizedAttributeInput text='a\r\nb\tc&#10;d'/>");
    expect_equal("a b c\nd", result.text);
  }

  [[= test{}]] void AttributesWithContainerRepresentations() {
    struct ContainerAttributeInput {
      [[= serial_xml::attribute]] std::vector<int> values;
      [[= serial_xml::attribute]] std::optional<std::vector<int>> maybe;
    };
    ContainerAttributeInput original{{1, 2}, std::vector<int>{3, 4}};
    auto xml = serial_xml::to_xml(original, false);
    expect_equal("<ContainerAttributeInput values=\"[1, 2]\" maybe=\"[3, 4]\"/>", xml);
    auto restored = serial_xml::from_xml<ContainerAttributeInput>(xml);
    expect_equal(original.values, restored.values);
    expect_equal(original.maybe, restored.maybe);
  }

  [[= test{}]] void UnicodeNamesAndProcessingInstructions() {
    struct[[= serial_xml::name{"résumé"}]] UnicodeNameInput {
      [[= serial_xml::name{"état"}]] int value;
    };
    expect_equal(
        7, serial_xml::from_xml<UnicodeNameInput>(
               "<?xml-stylesheet href='example'?><résumé><?work test?><état>7</état></résumé>")
               .value);
    expect_throws<serial_xml::deserialization_error>(
        [&] { serial_xml::from_xml<UnicodeNameInput>("<\xC2\x80/>"); });
    std::string override_name = "override";
    expect_equal(8, serial_xml::from_xml<UnicodeNameInput>("<override><état>8</état></override>",
                                                           override_name)
                        .value);
  }

  [[= test{}]] void EscapingAcrossSimdAndMaskBoundaries() {
    struct EscapeBoundaryInput {
      [[= serial_xml::attribute]] std::string attribute;
      std::string text;
      [[= serial_xml::raw]] std::string raw;
    };
    auto reference_escape = [](std::string_view input) {
      std::string output;
      for (char c : input) {
        switch (c) {
          case '<':
            output += "&lt;";
            break;
          case '>':
            output += "&gt;";
            break;
          case '&':
            output += "&amp;";
            break;
          case '"':
            output += "&quot;";
            break;
          case '\'':
            output += "&apos;";
            break;
          default:
            output += c;
        }
      }
      return output;
    };
    for (std::size_t size = 0; size <= 150; ++size) {
      std::string value;
      for (std::size_t i = 0; i < size; ++i) value += "<&a>\"b'c"[i % 8];
      auto escaped = reference_escape(value);
      EscapeBoundaryInput original{value, value, value};
      auto xml = serial_xml::to_xml(original, false);
      expect_equal("<EscapeBoundaryInput attribute=\"" + escaped + "\"><text>" + escaped +
                       "</text>" + escaped + "</EscapeBoundaryInput>",
                   xml, std::to_string(size));
      auto restored = serial_xml::from_xml<EscapeBoundaryInput>(xml);
      expect_equal(value, restored.attribute, std::to_string(size));
      expect_equal(value, restored.text, std::to_string(size));
      expect_equal(value, restored.raw, std::to_string(size));
    }
    for (std::size_t position = 0; position < 140; ++position) {
      std::string value(140, 'a');
      value[position] = '&';
      auto restored = serial_xml::from_xml<EscapeBoundaryInput>(
          serial_xml::to_xml(EscapeBoundaryInput{value, value, value}));
      expect_equal(value, restored.text, std::to_string(position));
    }
  }

  [[= test{}]] void RawPrecedenceAndOptionalRawDefaults() {
    struct RawPrecedenceChild {
      int value;
    };
    struct RawPrecedenceInput {
      [[= serial_xml::raw]] RawPrecedenceChild child;
      [[= serial_xml::raw]] std::optional<int> value;
    };
    RawPrecedenceInput original{{7}, 8};
    auto restored = serial_xml::from_xml<RawPrecedenceInput>(serial_xml::to_xml(original));
    expect_equal(7, restored.child.value);
    expect_equal(8, restored.value);
    struct OptionalRawInput {
      [[ = serial_xml::raw, = serial_xml::optional ]] std::string text = "default";
      [[ = serial_xml::raw, = serial_xml::optional, = serial_xml::iter{"item"} ]] std::vector<int>
          values{9};
    };
    auto absent = serial_xml::from_xml<OptionalRawInput>("<OptionalRawInput/>");
    expect_equal("default", absent.text);
    expect_equal((std::vector<int>{9}), absent.values);
  }

  [[= test{}]] void StringInputWithLiteralRootOverride() {
    struct StringRootOverrideInput {
      int value;
    };
    std::string xml = "<record><value>42</value></record>";
    const std::string const_xml = xml;
    expect_equal(42, serial_xml::from_xml<StringRootOverrideInput>(xml, "record").value);
    expect_equal(42, serial_xml::from_xml<StringRootOverrideInput>(const_xml, "record").value);
    std::string_view view = xml;
    expect_equal(42, serial_xml::from_xml<StringRootOverrideInput>(view, "record").value);
    expect_equal(const_xml, xml);
  }

  [[= test{}]] void BorrowedParserTextProducesOwningResults() {
    struct BorrowedTextInput {
      std::string text;
      std::vector<std::string> values;
    };
    std::string xml =
        "<BorrowedTextInput><text>long text &amp; decoded text owned by result</text>"
        "<values><element>first &lt; value</element><element>second value</element>"
        "</values></BorrowedTextInput>";
    auto result = serial_xml::from_xml<BorrowedTextInput>(xml);
    xml.assign(xml.size(), 'x');
    expect_equal("long text & decoded text owned by result", result.text);
    expect_equal((std::vector<std::string>{"first < value", "second value"}), result.values);
  }

  [[= test{}]] void ArenaOverflowPreservesDecodedValues() {
    struct ArenaOverflowInput {
      std::vector<std::string> values;
    };
    ArenaOverflowInput original;
    for (int i = 0; i < 600; ++i)
      original.values.push_back(std::to_string(i) + " long & escaped <text>");
    auto restored = serial_xml::from_xml<ArenaOverflowInput>(serial_xml::to_xml(original));
    expect_equal(original.values, restored.values);
  }

  [[= test{}]] void InPlaceInputMayAliasAnUpdatedField() {
    struct AliasedInputRecord {
      std::string source;
      int value;
    };
    AliasedInputRecord record{
        "<AliasedInputRecord><source>replacement</source><value>42</value></AliasedInputRecord>",
        0};
    serial_xml::from_xml(record, record.source);
    expect_equal("replacement", record.source);
    expect_equal(42, record.value);
  }

  [[= test{}]] void MixedTextNormalizationAndArenaLifetimes() {
    struct MixedArenaInput {
      [[= serial_xml::attribute]] std::string attribute;
      std::string text;
    };
    auto result = serial_xml::from_xml<MixedArenaInput>(
        "<MixedArenaInput attribute='é&#x1F600;\t&amp;&#13;'>"
        "<text>é&#x1F600;\r\n<![CDATA[<&>]]><!--gap-->tail</text></MixedArenaInput>");
    expect_equal("é😀 &\r", result.attribute);
    expect_equal("é😀\n<&>tail", result.text);
  }

  [[= test{}]] void AsciiFastPathValidatesEveryByteAndWordBoundary() {
    struct AsciiBoundaryInput {
      std::string value;
    };
    for (std::size_t position : {0u, 7u, 8u, 15u, 16u, 31u, 32u, 63u, 64u}) {
      for (unsigned byte = 0; byte <= 255; ++byte) {
        std::string text(96, 'a');
        text[position] = static_cast<char>(byte);
        auto xml = "<AsciiBoundaryInput><value>" + text + "</value></AsciiBoundaryInput>";
        bool valid = byte == 9 || byte == 10 || byte == 13 || (byte >= 32 && byte < 128);
        valid = valid && byte != '<' && byte != '&';
        if (valid) {
          if (byte == 13) text[position] = '\n';
          expect_equal(text, serial_xml::from_xml<AsciiBoundaryInput>(xml).value,
                       std::format("{}:{}", byte, position));
        } else {
          expect_throws<serial_xml::deserialization_error>(
              [&] { serial_xml::from_xml<AsciiBoundaryInput>(xml); },
              std::format("{}:{}", byte, position));
        }
      }
    }
  }

  [[= test{}]] void MalformedLateTextDoesNotUpdateInPlaceTarget() {
    struct ArenaAtomicParseInput {
      std::string first;
      std::string second;
    };
    ArenaAtomicParseInput original{"original first", "original second"};
    expect_throws<serial_xml::deserialization_error>([&] {
      serial_xml::from_xml(original,
                           "<ArenaAtomicParseInput><first>new first</first><second>invalid "
                           "&bad;</second></ArenaAtomicParseInput>");
    });
    expect_equal("original first", original.first);
    expect_equal("original second", original.second);
  }
};

struct[[= suite{}]] Prettify {
  [[= test{}]] void PreservesTextAndMixedContent() {
    for (const std::string xml :
         {"<root>hello</root>", "<root>  hello\n </root>", "<root>a<child/>b</root>",
          "<root><![CDATA[a<b>]]></root>", "<root xml:space='preserve'><child/></root>"})
      expect_equal(xml, serial_xml::prettify(xml));
    expect_equal("<root>\n  <text>hello</text>\n  <empty/>\n</root>",
                 serial_xml::prettify("<root><text>hello</text><empty/></root>"));
    struct PrettyTextRecord {
      std::string text;
    };
    const auto xml = serial_xml::prettify(clean_to_xml(PrettyTextRecord{"hello"}));
    expect_equal("hello", serial_xml::from_xml<PrettyTextRecord>(xml).text);
    expect_equal(xml, serial_xml::prettify(xml));
  }

  [[= test{}]] void HandlesQuotedMarkupCommentsAndInstructions() {
    expect_equal(
        "<?xml version='1.0'?>\n<root>\n  <!-- a > b -->\n  <?task a > b?>\n"
        "  <child attr='>'>hello</child>\n  <other><![CDATA[x>y]]></other>\n</root>",
        serial_xml::prettify("<?xml version='1.0'?><root><!-- a > b --><?task a > b?>"
                             "<child attr='>'>hello</child><other><![CDATA[x>y]]></other></root>"));
    expect_throws<serial_xml::deserialization_error>(
        [&] { serial_xml::prettify("<root><broken></root>"); });
  }

  [[= test{}]] void PreservesUtf8BomBeforeDeclaration() {
    const std::string xml = "\xEF\xBB\xBF<?xml version='1.0'?><root><text>hello</text></root>";
    expect_equal("\xEF\xBB\xBF<?xml version='1.0'?>\n<root>\n  <text>hello</text>\n</root>",
                 serial_xml::prettify(xml));
    expect_equal("\xEF\xBB\xBF<root>hello</root>",
                 serial_xml::prettify("\xEF\xBB\xBF<root>hello</root>"));
  }
};

struct[[= suite{}]] Metadata {
  [[= test{}]] void RenamedAttributeAndChildRoundTrip() {
    struct Record {
      [[ = serial_xml::attribute, = serial_xml::name{"key"} ]] int id;
      [[= serial_xml::name{"text"}]] std::string value;
    };
    const auto xml = clean_to_xml(Record{9, "a&b"});
    expect_equal("<Record key=\"9\"><text>a&amp;b</text></Record>", xml);
    auto result = serial_xml::from_xml<Record>(xml);
    expect_equal(9, result.id);
    expect_equal("a&b", result.value);
  }
};

int main(int argc, char** argv) {
  return run_tests<Serialization, Deserialization, Naming, Attributes, STL, Children, Nesting,
                   Iteration, Basic, Unpacking, Escaping, Formatting, Functions, Mocking,
                   FromString, FromXml, Prettify, Metadata>(argc, argv);
}
