#include "platform.h"
#include "platform_core_builtins.h"
#include "net.hpp"
#include <memory>
#include <utility>

void registerPlatformHandler(Interpreter *interp) {
  interp->registerBuiltinFn(std::make_shared<InputFn>());
  interp->registerBuiltinFn(std::make_shared<PrintFn>());
  interp->registerBuiltinFn(std::make_shared<NootFn>());

  // net module
  interp->registerBuiltinFn(std::make_shared<RequestFn>("REQUEST", 1));
  interp->registerBuiltinFn(std::make_shared<GetFn>("GET", 1));
  interp->registerBuiltinFn(std::make_shared<PostFn>("POST", 0));
  interp->registerBuiltinFn(std::make_shared<PutFn>("PUT", 1));
  interp->registerBuiltinFn(std::make_shared<DeleteFn>("DELETE", 1));
  interp->registerBuiltinFn(std::make_shared<PatchFn>("PATCH", 1));
  interp->registerBuiltinFn(std::make_shared<HeadFn>("HEAD", 1));
  interp->registerBuiltinFn(std::make_shared<OptionsFn>("OPTIONS", 1));

  interp->registerBuiltinFn(std::make_shared<SessionConstructorFn>());
  interp->registerBuiltinFn(std::make_shared<NetInitFn>());
  interp->registerBuiltinFn(std::make_shared<NetShutdownFn>());
}
