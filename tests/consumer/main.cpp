import std;
import serial_xml;

struct Person {
  int age;
  std::string favorite_food;
};

struct[[= serial_xml::name{"order"}]] Order {
  [[= serial_xml::attribute]] int id;
  [[= serial_xml::iter{"item"}]] std::vector<std::string> items;
};

int main() {
  const auto xml = serial_xml::to_xml(Person{3, "pizza"});
  std::print("{}", xml);
  const auto person = serial_xml::from_xml<Person>(xml);
  if (person.age != 3 || person.favorite_food != "pizza") return 1;

  const Order order{7, {"A&B", "<C>"}};
  const auto encoded = serial_xml::to_xml(order, false);
  if (encoded != R"(<order id="7"><items><item>A&amp;B</item><item>&lt;C&gt;</item></items></order>)")
    return 2;
  const auto restored = serial_xml::from_xml<Order>(encoded);
  if (restored.id != order.id || restored.items != order.items) return 3;

  try {
    serial_xml::from_xml<Order>("<order><items/></order>");
  } catch (const serial_xml::deserialization_error&) {
    return 0;
  }
  return 4;
}
