# 0.8.0  
- manage object attributes.  

# 0.7.0  
- try/catch.  
- compiles libs for the vita.  
- (B) Flex~~Tape~~RRay with: `flexrray`, `flexrray.get`, `flexrray.set`, `flexrray.len`, `flexrray.search`, `flexrray.hasType`, `flexrray.dump`, `flexrray.load`.  
- added b64 conversion functions.  

# 0.6.0  
- lambda functions.  
- (B) String tools with: `to_string`, `split`, `find`, `replace`, `join`, `startswith`, `endswith`, `rmprefix`, `rmsuffix`.
- module: net.  
- module template.  
- compat for debian buster (up to 8 years of backwards compatibility).  
- compat for alpine (statically link musl, no dlfcn).  

# v0.5.1  
- complete rewrite for the locale engine.  
- made imports (nin and linux .so) only require the name (and not require libcarrot_ for linux .so).  
- added Carrie-chan locale.  

# 0.5.0  
- refactor for locale support.  
- added LOLCAT locale.  
- added catgirl locale.  

# v0.4.0  
- function kwargs default value.  

# v0.3.0  
- continue and break.  
- bytes as a builtin type.  
- bug fixes: linux module loader, scope depth.  
- module: Discord RPC.  

# v0.2.0  
- mutex locks.  
- global variables.  
- constant variables.  
- scope isolation.  
- class inheritance.  
- function overriding.  
- scope GC.  
- bug fixes: environment lockups, async crashes.  
- bug fixes: scope dereferences, visitor refactor.  
- module: Entropy.  
- utilities: `version`.  


# v0.1.0  
- variable definitions.  
- if statements.  
- while statements.  
- function declarations.  
- arrays.  
- class declarations.  
- "new" instantiation.  
- C++ API.  
- coroutines.  
- shared global library.  
- platform dependant builtins.  
- custom types.  
- utilities: `argv`, `exit`, `import`, `system`, `free`.  
- utilities: `len`, `push`, `pop`, `type`, `clock`, `num`, `sleep`.  
