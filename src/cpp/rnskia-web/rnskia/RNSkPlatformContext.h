// React Native Skia's recorder includes this header. A page has one thread:
// the recorder never gets a platform context there.
#pragma once

#include <functional>

namespace RNSkia {

class RNSkPlatformContext {
 public:
  void runOnMainThread(std::function<void()> task) { task(); }
};

}  // namespace RNSkia
