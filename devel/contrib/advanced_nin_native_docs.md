# Advanced Nin natives  
So you've read `making_a_module_in_cpp.md`, you made a `NinNative`, and then you wrote `if (f == "x")` for the thirty ninth time... qwq  
This doc is about the helpers that do that part for you, and about making your natives play nicely with `probe`  

## What you get in `carrot_module.h`  
- the `Value` types (`NinCallable`, `NinNative` and the rest)  
- `LOC` and the `LOC_IDs` for localized error messages  
- the helpers: `getType`, `checkArgs`, `isInt`, `isTruthy`, `isEqual`, `valueToString`, `strSplit`, `strJoin`, `strReplace`  
- `b64Encode` and `b64Decode`  
- the binding tools: `bindFields`, `nativeField`, `nativeReadOnly`, `nativeMethod`  
- `AppImageUtils` for finding your assets  
*Most of these happened as a happy accident cause I couldn't be arsed to put them in more separated files qwq*  

## `listFields`, the new member of `NinNative`  
`NinNative` now has three callbacks: `getField`, `setField` and `listFields`  
`listFields` returns the names your native answers to, it's optional, but without it `probe.listattr` can't list your type  

> [!WARNING]  
> This made `NinNative` bigger, so **every module built against an older header must be rebuilt**... qwq  
> C++ has no stable ABI and it will not be polite about it *trust me...*  

## `bindFields`, write each field once  
You give `bindFields` your native and a list of names, it generates `getField`, `setField` and `listFields` for you  
Here's a whole module:  
```cpp
#include "carrot_module.h"

struct Cat {
  std::string name = "Mochi";
  int hp = 50;
  double speed = 1.5;
  std::string mood = "sleepy";
  const int lives = 9;
};

struct CatFn : NinCallable {
  int arity() override { return 0; }
  std::string name() override { return "cat"; }

  Value call(std::vector<Value>) override {
    auto cat = std::make_shared<Cat>();
    auto native = std::make_shared<NinNative>();
    native->typeName = "cat";
    native->data = cat;

    bindFields(native, {
        {"name", nativeReadOnly(cat, &Cat::name)},
        {"hp", nativeField(cat, &Cat::hp)},
        {"speed", nativeField(cat, &Cat::speed)},
        {"lives", nativeField(cat, &Cat::lives)},
        {"is_tired", {[cat]() -> Value { return cat->hp < 20; }, nullptr}},
        {"mood",
         {[cat]() -> Value { return cat->mood; },
          [cat](Value v) {
            auto mood = nativeFromValue<std::string>(v);
            if (mood.empty())
              throw std::runtime_error("mood: cats always have a mood.");
            cat->mood = mood;
          }}},
        {"feed",
         nativeMethod("feed", 1, [cat](std::vector<Value> &args) -> Value {
           if (!checkArgs(args[0], "number"))
             throw std::runtime_error("feed(): expects a number.");
           double food = std::get<double>(args[0]);
           if (!isInt(food) || food < 0 || food > 100)
             throw std::runtime_error("feed(): expects an int from 0 to 100.");
           cat->hp += static_cast<int>(food);
           return static_cast<double>(cat->hp);
         })},
    });

    return native;
  }
};

extern "C" void carrot_module_init(std::unordered_map<std::string, Value> *out) {
  (*out)["cat"] = std::make_shared<CatFn>();
}
```
In Nin the object returned by `cat()` now has `name`, `hp`, `speed`, `lives`, `is_tired`, `mood` and `feed()`  

### The entry types  
| Entry | What you get |  
|---|---|  
| `nativeField(obj, &T::member)` | read and write, type checked, read only if the member is `const` |  
| `nativeReadOnly(obj, &T::member)` | read only |  
| `{getter, setter}` | your own logic, pass `nullptr` as the setter for read only |  
| `nativeMethod(name, argc, body)` | a function with a fixed amount of args and no kwargs |  

### Which member types work?  
Numbers (`int`, `float`, `double`, etc...), `bool`, `std::string`, `uint8_t`, `Value`, and the `shared_ptr` types that `Value` already holds (like `std::shared_ptr<NinArray>`)  
Integer members reject decimals and out of range numbers, so `c.hp = 1.5;` is an error and not a silent cut  
For anything else (like a `std::vector`) write your own getter and setter  

> [!WARNING]  
> `nativeFromValue` throws a `NativeTypeError`, which is **NOT** a `std::runtime_error`. Inside a `bindFields` setter it gets turned into a proper error for you, anywhere else (like a `nativeMethod` body) use `checkArgs` instead  

### Things that will bite you :3  
- set `typeName` **before** calling `bindFields`, the error messages remember it  
- `bindFields` replaces `getField`, `setField` and `listFields`, so call it once with everything, and if you want a custom version of one of them assign it **after**  
- capture your data (`cat`) in lambdas, never `native` itself, or it will keep itself alive forever and leak  

## Poking at things with `probe`  
`probe` is like python's `getattr` family, it works on instances, classes, modules and natives  

| Function | What it does |  
|---|---|  
| `probe.getattr(obj, name)` | gets the attribute, instance methods come already bound |  
| `probe.hasattr(obj, name)` | true or false |  
| `probe.setattr(obj, name, value)` | sets it, classes are read only |  
| `probe.listattr(obj)` | sorted array of names |  

```js
let c = cat();
print(probe.listattr(c));
print(probe.hasattr(c, "hp"));
probe.setattr(c, "speed", 3);
print(probe.getattr(c, "feed")(10));
```

> [!NOTE]  
> If you write `getField` by hand and skip `listFields`, make sure unknown names **throw**. If they return nil instead, `probe.hasattr` will happily say true to everything  

## Using a native you didn't make  
Since methods are just fields that return a `NinCallable`, your module can use natives like `flexrray` without having its header:  
```cpp
Value flexGet(const Value &obj, const std::string &key) {
  if (getType(obj) != "flexrray")
    throw std::runtime_error("flexGet(): expects a flexrray.");
  auto native = std::get<std::shared_ptr<NinNative>>(obj);
  auto get = std::get<std::shared_ptr<NinCallable>>(native->getField("get"));
  return get->call({Value(key)});
}
```

## Localized errors  
`bindFields` already uses the locale files for unknown fields, read only fields and wrong types  
Your own messages can be plain `std::runtime_error`s like above (start them with "functionName():"), or you can reuse an existing ID, like `throw std::runtime_error(LOC(UNDEF_PROPERTY, name));`  

> [!NOTE]  
> New IDs go at the **end** of `LOC_ID_LIST` with a line in every locale file. Adding one in the middle shifts the numbers and already built modules will say very silly things  

That's it! go make something weird :3c  
