import std;
import serial_xml;

struct[[= serial_xml::name{"settings"}]] Settings {
  [[= serial_xml::attribute]] int revision;
  [[= serial_xml::name{"profile_name"}]] std::string profile;
};

int main() {
  constexpr std::string_view input =
      R"(<settings revision="3"><profile_name>Test &amp; QA</profile_name></settings>)";
  std::println("Input:  {}", input);
  auto settings = serial_xml::from_xml<Settings>(input);
  if (settings.revision != 3 || settings.profile != "Test & QA") {
    std::println("Unexpected settings values");
    return 1;
  }

  settings.revision = 4;
  const auto output = serial_xml::to_xml(settings, false);
  std::println("Output: {}", output);
  if (output != R"(<settings revision="4"><profile_name>Test &amp; QA</profile_name></settings>)") {
    std::println("Unexpected settings XML");
    return 1;
  }
}
