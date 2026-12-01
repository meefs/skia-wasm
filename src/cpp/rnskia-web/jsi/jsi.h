/*
 * The part of JSI that React Native Skia's recorder uses (src/cpp/rnskia),
 * over emscripten::val: the recorder reads the props of the scene graph with
 * it as it does on a native runtime. This is a facade, not a JSI runtime:
 * there are no host objects or host functions, and Runtime only stands for
 * the page.
 */
#pragma once

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <emscripten/val.h>

namespace facebook::jsi {

using emscripten::val;

class Object;
class Array;
class Function;
class String;
class ArrayBuffer;

class Runtime {
 public:
  Object global();
};

class JSError : public std::runtime_error {
 public:
  JSError(Runtime&, const std::string& message)
      : std::runtime_error(message) {}
  JSError(Runtime&, const char* message) : std::runtime_error(message) {}
};

class JSINativeException : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

class PropNameID {
 public:
  static PropNameID forAscii(Runtime&, const char* name) {
    return PropNameID(name);
  }
  static PropNameID forAscii(Runtime&, const std::string& name) {
    return PropNameID(name);
  }
  static PropNameID forUtf8(Runtime&, const std::string& name) {
    return PropNameID(name);
  }
  const std::string& name() const { return fName; }
  std::string utf8(Runtime&) const { return fName; }

 private:
  explicit PropNameID(std::string name) : fName(std::move(name)) {}
  std::string fName;
};

/** A JS value. Holds the val of anything but undefined. */
class Value {
 public:
  Value() : fValue(val::undefined()) {}
  Value(bool b) : fValue(b) {}         // NOLINT
  Value(double d) : fValue(d) {}       // NOLINT
  Value(int i) : fValue(static_cast<double>(i)) {}  // NOLINT
  Value(std::nullptr_t) : fValue(val::null()) {}    // NOLINT
  explicit Value(val v) : fValue(std::move(v)) {}
  Value(Runtime&, const Value& other) : fValue(other.fValue) {}
  Value(Runtime&, const Object& object);
  Value(Runtime&, const String& string);
  Value(Value&&) = default;
  Value& operator=(Value&&) = default;
  Value(const Value&) = default;
  Value& operator=(const Value&) = default;

  static Value undefined() { return Value(); }
  static Value null() { return Value(nullptr); }

  bool isUndefined() const { return fValue.isUndefined(); }
  bool isNull() const { return fValue.isNull(); }
  bool isBool() const { return fValue.isTrue() || fValue.isFalse(); }
  bool isNumber() const { return fValue.isNumber(); }
  bool isString() const { return fValue.isString(); }
  bool isBigInt() const { return fValue.typeOf().as<std::string>() == "bigint"; }
  bool isSymbol() const { return fValue.typeOf().as<std::string>() == "symbol"; }
  bool isObject() const {
    if (fValue.isNull() || fValue.isUndefined()) {
      return false;
    }
    const auto type = fValue.typeOf().as<std::string>();
    return type == "object" || type == "function";
  }

  bool getBool() const { return fValue.as<bool>(); }
  bool asBool() const {
    if (!isBool()) {
      throw JSINativeException("Value is not a boolean");
    }
    return getBool();
  }
  double getNumber() const { return fValue.as<double>(); }
  double asNumber() const {
    if (!isNumber()) {
      throw JSINativeException("Value is not a number");
    }
    return getNumber();
  }
  String getString(Runtime&) const;
  String asString(Runtime&) const;
  String toString(Runtime&) const;
  Object getObject(Runtime&) const;
  Object asObject(Runtime&) const;

  bool strictEquals(Runtime&, const Value& other) const {
    return fValue.strictlyEquals(other.fValue);
  }
  static bool strictEquals(Runtime& runtime, const Value& a, const Value& b) {
    return a.strictEquals(runtime, b);
  }

  const val& raw() const { return fValue; }

 private:
  val fValue;
};

class String {
 public:
  explicit String(val v) : fValue(std::move(v)) {}
  static String createFromAscii(Runtime&, const std::string& text) {
    return String(val(text));
  }
  static String createFromUtf8(Runtime&, const std::string& text) {
    return String(val(text));
  }
  std::string utf8(Runtime&) const { return fValue.as<std::string>(); }
  const val& raw() const { return fValue; }

 private:
  val fValue;
};

class Object {
 public:
  explicit Object(val v) : fValue(std::move(v)) {}
  explicit Object(Runtime&) : fValue(val::object()) {}

  Value getProperty(Runtime&, const char* name) const {
    return Value(fValue[name]);
  }
  Value getProperty(Runtime& runtime, const std::string& name) const {
    return getProperty(runtime, name.c_str());
  }
  Value getProperty(Runtime& runtime, const PropNameID& name) const {
    return getProperty(runtime, name.name().c_str());
  }
  Value getProperty(Runtime&, const String& name) const {
    return Value(fValue[name.raw()]);
  }

  // `in`: an inherited property or a getter of the prototype counts, as in
  // JSI.
  bool hasProperty(Runtime&, const char* name) const {
    return val(name).in(fValue);
  }
  bool hasProperty(Runtime& runtime, const std::string& name) const {
    return hasProperty(runtime, name.c_str());
  }
  bool hasProperty(Runtime& runtime, const PropNameID& name) const {
    return hasProperty(runtime, name.name().c_str());
  }

  template <typename T>
  void setProperty(Runtime&, const char* name, T&& value) {
    fValue.set(name, toVal(std::forward<T>(value)));
  }

  bool isArray(Runtime&) const {
    return val::global("Array").call<bool>("isArray", fValue);
  }
  bool isFunction(Runtime&) const {
    return fValue.typeOf().as<std::string>() == "function";
  }
  bool instanceOf(Runtime&, const Function& constructor) const;
  bool isArrayBuffer(Runtime&) const {
    return fValue.instanceof(val::global("ArrayBuffer"));
  }

  Array asArray(Runtime&) const;
  Array getArray(Runtime&) const;
  Function asFunction(Runtime&) const;
  Function getFunction(Runtime&) const;
  Function getPropertyAsFunction(Runtime&, const char* name) const;
  Object getPropertyAsObject(Runtime& runtime, const char* name) const {
    return getProperty(runtime, name).asObject(runtime);
  }
  Array getPropertyNames(Runtime&) const;
  ArrayBuffer getArrayBuffer(Runtime&) const;

  const val& raw() const { return fValue; }

 protected:
  static val toVal(const Value& value) { return value.raw(); }
  static val toVal(const Object& object) { return object.raw(); }
  static val toVal(const String& string) { return string.raw(); }
  static val toVal(double number) { return val(number); }
  static val toVal(int number) { return val(static_cast<double>(number)); }
  static val toVal(bool b) { return val(b); }
  static val toVal(const char* text) { return val(text); }
  static val toVal(const std::string& text) { return val(text); }

  val fValue;
};

class Array : public Object {
 public:
  explicit Array(val v) : Object(std::move(v)) {}
  Array(Runtime&, size_t length)
      : Object(val::global("Array").new_(static_cast<double>(length))) {}

  size_t size(Runtime&) const { return fValue["length"].as<size_t>(); }
  size_t length(Runtime& runtime) const { return size(runtime); }
  Value getValueAtIndex(Runtime&, size_t i) const {
    return Value(fValue[static_cast<unsigned>(i)]);
  }
  template <typename T>
  void setValueAtIndex(Runtime&, size_t i, T&& value) {
    fValue.set(static_cast<unsigned>(i), toVal(std::forward<T>(value)));
  }
};

class Function : public Object {
 public:
  explicit Function(val v) : Object(std::move(v)) {}

  template <typename... Args>
  Value call(Runtime&, Args&&... args) const {
    return Value(fValue(toVal(std::forward<Args>(args))...));
  }
  template <typename... Args>
  Value callWithThis(Runtime&, const Object& self, Args&&... args) const {
    return Value(fValue.call<val>("call", self.raw(),
                                  toVal(std::forward<Args>(args))...));
  }
  template <typename... Args>
  Value callAsConstructor(Runtime&, Args&&... args) const {
    return Value(fValue.new_(toVal(std::forward<Args>(args))...));
  }
};

/**
 * The bytes of an ArrayBuffer, copied into wasm memory: JS memory is out of
 * reach of a pointer. Read-only.
 */
class ArrayBuffer : public Object {
 public:
  explicit ArrayBuffer(val v) : Object(std::move(v)) {
    fBytes = emscripten::convertJSArrayToNumberVector<uint8_t>(
        val::global("Uint8Array").new_(fValue));
  }
  size_t size(Runtime&) const { return fBytes.size(); }
  size_t length(Runtime& runtime) const { return size(runtime); }
  uint8_t* data(Runtime&) { return fBytes.data(); }

 private:
  std::vector<uint8_t> fBytes;
};

inline Object Runtime::global() { return Object(val::global()); }

inline Value::Value(Runtime&, const Object& object) : fValue(object.raw()) {}
inline Value::Value(Runtime&, const String& string) : fValue(string.raw()) {}

inline String Value::getString(Runtime&) const { return String(fValue); }
inline String Value::asString(Runtime& runtime) const {
  if (!isString()) {
    throw JSINativeException("Value is not a string");
  }
  return getString(runtime);
}
inline String Value::toString(Runtime&) const {
  return String(val::global("String")(fValue));
}
inline Object Value::getObject(Runtime&) const { return Object(fValue); }
inline Object Value::asObject(Runtime& runtime) const {
  if (!isObject()) {
    throw JSINativeException("Value is not an object");
  }
  return getObject(runtime);
}

inline Array Object::asArray(Runtime& runtime) const {
  if (!isArray(runtime)) {
    throw JSINativeException("Object is not an array");
  }
  return Array(fValue);
}
inline Array Object::getArray(Runtime&) const { return Array(fValue); }
inline Function Object::asFunction(Runtime& runtime) const {
  if (!isFunction(runtime)) {
    throw JSINativeException("Object is not a function");
  }
  return Function(fValue);
}
inline Function Object::getFunction(Runtime&) const { return Function(fValue); }
inline Function Object::getPropertyAsFunction(Runtime& runtime,
                                              const char* name) const {
  return getProperty(runtime, name).asObject(runtime).asFunction(runtime);
}
inline bool Object::instanceOf(Runtime&, const Function& constructor) const {
  return fValue.instanceof(constructor.raw());
}
inline Array Object::getPropertyNames(Runtime&) const {
  return Array(val::global("Object").call<val>("keys", fValue));
}
inline ArrayBuffer Object::getArrayBuffer(Runtime&) const {
  return ArrayBuffer(fValue);
}

}  // namespace facebook::jsi
