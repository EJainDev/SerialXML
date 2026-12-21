export module serial_xml:errors;

import std;

namespace serial_xml {
export class deserialization_error : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};
}  // namespace serial_xml
