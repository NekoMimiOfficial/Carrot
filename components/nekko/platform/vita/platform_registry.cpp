#include "platform.h"
#include "platform_core_builtins.h"
#include <memory>
#include <utility>

void registerPlatformHandler(Interpreter *interp) {
  interp->registerBuiltinFn(std::make_shared<InputFn>());
  interp->registerBuiltinFn(std::make_shared<PrintFn>());
  interp->registerBuiltinFn(std::make_shared<NootFn>());
}
