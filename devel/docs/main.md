# Carrot  
This document aims to make you understand and use the ninjin language of the carrot UI toolkit, carrot is a trademark owned by NekoMimi <nekomimi@tilde.team> 2026.  
You may not claim ownership of said name nor project, licensed by the Apache2 license.  

Carrot is the interpreter for the Ninjin language, runs on the embedded core (Nekko) and provides the optimal way to experience this language.  
Ninjin is a simple language to learn with sensible expression evaluation and is brackets and semi-colon dependent, it brings you the simplicity of an easy language like python but with good syntax and never has you guessing what the outcome of an expression would be!  

# Grammar  

| Keyword | Example | Description |  
| --- | --- | --- |  
| `let` | `let x = 1;` | A variable, the value is optional. |  
| `const` | `const PI = 3.14;` | Can't be changed, const arrays are frozen too. |  
| `global` | `global i = 0;` | Child scopes can change it. |  
| `mutex` | `mutex hits = 0;` | Same as `global` for now, every variable is already thread safe. |  
| `free` | `free x;` | Bye bye x. |  
| `if` / `else` | `if (x) {} else {}` | If you need this explained, qwq. |  
| `while` | `while (x) {}` | |  
| `for` | `for (let i = 0; i < 3; i = i + 1) {}` | No `++` here. |  
| `break` / `continue` | `break;` | |  
| `fun` | `fun hi() {}` | |  
| `return` | `return x;` | |  
| `class` | `class Cat {}` | |  
| `:` | `class Lion : Cat {}` | Inheritance. |  
| `new` | `new Cat()` | Optional, `Cat()` works too. |  
| `this` | `this.name` | |  
| `super` | `super(name);` | Calls the parent's `init`. |  
| `override` | `override fun meow() {}` | Replaces a parent method. |  
| `try` / `catch` | `try {} catch (e) {}` | |  
| `throw` | `throw "oops";` | Throw anything, even a cat. |  
| `async` | `async fun job() {}` | |  
| `await` | `await x` | Only inside `async` functions. |  
| `coroutine` | `coroutine job()` | Runs an async function in the background. |  

Comments are `//` and `/* */`  

## Values  
| Type | Looks like |  
| --- | --- |  
| `number` | `5`, `3.14` |  
| `string` | `"hi\n"`, escapes: `\n` `\t` `\r` `\"` `\\` |  
| `bool` | `true`, `false` |  
| `nil` | `nil` |  
| `byte` | `0xff`, two hex digits at most |  
| `array` | `[1, "two", [3]]` |  
| `function` | `fun` or a lambda |  
| `class`, `instance`, `module` | you'll meet them below |  

Natives report their own type name, like `flexrray`  

## Operators  
`+ - * / %`, `== != < <= > >=`, `!`, `&&` or `and`, `||` or `or`  
`+` glues strings to anything: `"hp: " + 5`  
Only `nil`, `false` and `0` are falsy, yes `""` is truthy, no we won't talk about it  

```js
let name = nil or "Mochi";
```

Arrays and strings take negative indexes, only arrays can be assigned into  
```js
let a = [1, 2, 3];
a[-1] = 9;
```

## Scopes, read this one qwq  
You can't reuse a name that's visible from where you are, that includes function params and builtins, so no `let len = 3;`  

Assigning to an outer `let` from inside a block or function only changes a local copy, use `global` if you want the real one to change  
```js
global i = 0;
while (i < 3) {
  i = i + 1;
}
```
With `let` that loop never ends, ask me how i know  

## Functions  
```js
fun greet(name, mark = "!") {
  return "hi " + name + mark;
}

greet("Mochi", mark = "?");
```
Params with defaults go last  

## Lambdas  
```js
let add = [](a, b) { return a + b; };
```

| Capture | What you get |  
| --- | --- |  
| `[]` | globals only (the builtins and your top level) |  
| `[x]` | that plus a copy of `x` |  
| `[&x]` | that plus the real `x` |  
| `[=]` | a copy of everything you can see |  
| `[&]` | the current scope itself |  

```js
let n = 1;
let bump = [&n]() { n = n + 1; };
bump();
```

## Classes  
```js
class Cat {
  fun init(name) { this.name = name; }
  fun speak() { return "meow"; }
}

class Lion : Cat {
  fun init(name) { super(name); }
  override fun speak() { return "ROAR"; }
}

let leo = Lion("Leo");
```
- redefining a parent method without `override` is an error  
- `init` is **not** inherited, write one and call `super()`  

## Errors  
```js
try {
  throw value_error("not a cat", 2);
} catch (e: value_error) {
  print("{}", e.message);
} catch (e) {
  print("{}", e);
}
```
Built-in classes: `exception`, and its children `runtime_error`, `type_error`, `value_error`, `index_error`, `name_error`, `io_error`  
They take `(message = "", ret = 1)` and have `.message`, `.ret` and `.type`, `ret` is the exit code if nobody catches it  
Errors from the interpreter itself arrive as `runtime_error`  

```js
class cat_error : exception {
  fun init(msg) { super(msg); }
}
```

## Async and coroutines  
```js
async fun nap(ms) {
  sleep(ms);
  return "rested";
}

let c = coroutine nap(500);
c.run();
print("{}", c.yield("still napping"));
```
| Method | What it does |  
| --- | --- |  
| `.run()` | starts it on a background thread, once |  
| `.yield(x)` | the result if it's done, else `x` |  

> [!NOTE]  
> An error inside a coroutine doesn't reach you, the result is just `nil`  

# Built-ins  

## Core  
| Function | Description |  
| --- | --- |  
| `import(path)` | Loads `path.nin` from next to your script, `"@name"` loads an installed module. |  
| `type(x)` | The type name as a string. |  
| `num(x)` | String or number into a number. |  
| `len(x)` | Length of a string or array. |  
| `push(arr, x)` | Adds to the end, returns the array. |  
| `pop(arr)` | Removes and returns the last one. |  
| `sleep(ms)` | Zzz. |  
| `clock()` | Unix time in seconds, with milliseconds. |  
| `system(cmd)` | Runs a shell command, returns `"[exit code: N]"`. |  
| `argv()` | Array of args. |  
| `exit()` | Exits, use `exit(exit_code=1)` for a code, `exit(1)` still exits with 0. (*fix soon tm*) |  
| `b64_encode(x)` | Anything to base64, it encodes how it prints. |  
| `b64_decode(s)` | And back, to a string. |  
| `flexrray()` | A new flexrray, see below. |  

`version` is a variable, not a function, it holds the version string  

## Platform: Linux  
| Function | Description |  
| --- | --- |  
| `print(fmt, ...)` | `{}` gets replaced, `fmt` must be a string, takes `end=`. |  
| `noot(x)` | Prints one value of any type, noot noot. |  
| `input(prompt)` | Reads a line. |  
| `loadmodule(name)` | Loads `libcarrot_name.so` next to your script, `"@name"` for installed ones. |  

```js
print("{} has {} lives", "Mochi", 9);
print("no newline", end="");
```

## Platform: Vita  
So umm... since i dont wanna do a custom dlloader i decided to hardcode the libraries i need into the vita build so that includes:
- core commands: `input`, `print`, `noot`. (you can use them over wireless serial, aka my custom own thing :3)  
- slightly custom `net` library feat: `Session`, `REQUEST`, `GET`, `POST`, `PUT`, `DELETE`, `PATCH`, `HEAD`, `OPTIONS`, `net_init`, `net_shutdown`.  

There may or may not be some secret functions, we're not telling :3c  

## `string`  
| Function | Description |  
| --- | --- |  
| `string.to_string(x)` | Anything into a string. |  
| `string.split(s, delim)` | Into an array. |  
| `string.join(arr, delim)` | And back. |  
| `string.find(s, sub, start)` | Index or `-1`, all 3 args are required, `-1` as start means from the beginning. |  
| `string.replace(s, old, new)` | Replaces all of them. |  
| `string.startswith(s, x)` | |  
| `string.endswith(s, x)` | |  
| `string.rmprefix(s, x)` | |  
| `string.rmsuffix(s, x)` | |  

## `flexrray`  
A map with string keys that holds anything, even more flexrrays, made for JSON  

| Method | Description |  
| --- | --- |  
| `.get(key)` | The value or `nil`. |  
| `.set(key, value)` | `f.x = 1` won't work, use this. |  
| `.len()` | Number of keys, the global `len()` won't take it. |  
| `.search(value)` | First matching key or `-1`. |  
| `.hasType(name)` | `true` if any value is that type. |  
| `.dump(format)` | `"json"` or `"xml"` string. |  
| `.load(text, format)` | Replaces the contents. |  

```js
let f = flexrray();
f.load("{\"name\": \"Mochi\"}", "json");
print("{}", f.get("name"));
```
- JSON objects become flexrrays and JSON arrays become normal arrays, the top level must be an object  
- XML only reads the layout `.dump("xml")` writes  
- functions, classes, instances, modules and other natives can't be dumped  

## `probe`  
| Function | Description |  
| --- | --- |  
| `probe.getattr(obj, name)` | Gets it, methods come bound on instances. |  
| `probe.hasattr(obj, name)` | `true` or `false`. |  
| `probe.setattr(obj, name, value)` | Sets it, classes are read only. |  
| `probe.listattr(obj)` | Sorted array of names. |  

Works on instances, classes, modules and natives  
```js
probe.listattr(string);
```

# Locales  
Error messages have personalities, set `CARROT_LOCALE` to `carrie` (default), `default`, `catgirl`, `lolcat` or `lolcat_plus` (more soon tm)  

# You've got experience!  
That's it :D *for now*  
You now know everything you need to know to use this language :3  
anything else falls under learning external libraries *or writing your own which you'll need to read the nice long docs in the `devel` folder :3c*  
So umm.. enjoy :D  
