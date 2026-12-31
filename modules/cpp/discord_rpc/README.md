# Discord RPC on Carrot  
This module provides an asynchronous Discord RPC experience running in the background so you never have to deal with coro tasks since everything is handled in the background.  
This module has been fully rewritten AGAIN, this time to use the actual new and improved ~~3DS XL~~ **nekocord++**, my own written from scratch C++ Discord RPC lib... qwq  
No more archived libraries, no more deprecated SDKs, no more modified version of the old and deproved but imporoved `discord-rpc` qwq  
*well if you wanna use it yourself you're free to add the `nekocord++.hpp` file to your project, this falls under the carrot license which is Apache2 tho.  

# Building  
welp... good news, there's no library to build first anymore :3  

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
cmake --install build --config Release
```

That's it!! It lands in `~/.local/lib/carrot/CAPI` (or `%USERPROFILE%\.local\lib\carrot\CAPI` for the windblows people... *yes i added windblows support... dunno if that works tho*)  

# Where does it run?  
| OS | Our amazing proprietary but FOSS solution to get it to talk to the discord app... *or aaRPC* |
| - | - |
| Linux, BSD | Unix socket |
| macOS | Unix socket (ofc lol) |
| Windows | Named pipe (because windblows has to be special...) |

Build it with a compiler that gets along (ABI wise) with the one that built Carrot, or things will explode :3  
*like i think unless you x-compile or something idk i can try to x-compile for windblows on linux but too much hassle...*  

If you're on windblows and the linker starts being a beach about `LOC_Internal`, feed it Carrot's import library, I haven't tested this so idk but it should go liek this:  

```sh
cmake -S . -B build -DCARROT_IMPORT_LIB=C:/path/to/carrot.lib
```

# What can this do?  
Let's look at a cool example with the new features:  
```js
let d = loadmodule("@discord_rpc");
let rpc = d.createDiscordRPC("YOUR_APP_CLIENT_ID_PLS");

let imgURL = "https://nekomimi.nekos.team/res/misc/bafkreic343yqfehtx7epkxkz4ugydskriry4lqgq6fmmgkuequlgkcfgca.webp";

rpc.updatePresence(
    type=2,
    state="You can (not) save me",
    details="Neko is listening to",
    largeImageKey=imgURL,
    startTimestamp=clock(),
    button1_label="Hello, world!",
    button1_url="https://nekomimi.nekos.team"
);
```

Some of the `updatePresence` fields contains (all optional, and each call replaces the whole presence):  
| Field | Description |
| - | - |
| `type` | Activity type: 0=Playing (default), 2=Listening, 3=Watching, 5=Competing |
| `statusDisplayType` | What shows in your status line: 0=App name (default), 1=`state`, 2=`details` |
| `details` | First line in the presence (yes, first, even tho `state` usually gets typed first qwq) |
| `detailsUrl` | Link opened when clicking `details` |
| `state` | Second line in the presence |
| `stateUrl` | Link opened when clicking `state` |
| `startTimestamp` | The value you were looking for (unix time!) |
| `endTimestamp` | The value you were also looking for |
| `largeImageKey` | Large image key or URL |
| `largeImageText` | Hover text for large image |
| `largeImageUrl` | Link opened when clicking the large image |
| `smallImageKey` | Small image key or URL |
| `smallImageText` | Hover text for small image |
| `smallImageUrl` | Link opened when clicking the small image |
| `partyId` | Identifier to group users into the same party, needs `partyMax` |
| `partySize` | Number of players in the party |
| `partyMax` | Max number of players in the party, needs `partyId` |
| `joinSecret` | Secret string to be sent when clicking the ask to join button |
| `spectateSecret` | Secret string to be sent when clicking the... spectate button..?? that exists?? |
| `matchSecret` | Honestly... isn't this the same as `spectateSecret`? |
| `instance` | I umm... think this has to do with telling discord if you're in a game lobby or not, 0/1 values |
| `button1_label` | (finally) label for first RPC button, max 32 bytes |
| `button1_url` | (finally) url for first RPC button, `http(s)://` only, max 512 bytes |
| `button2_label` | (finally) label for second RPC button |
| `button2_url` | (finally) url for second RPC button |

Oh btw... discord does not let you have buttons AND secrets in the same presence... pick one qwq  

`updatePresence` gives you `true` when the presence got sent (or saved for when discord shows up), and `false` if your values are wonky, discord says no, or you already stopped the session.  

looks neat right? :3c  
we also provide:  

| Method | What it does |
| - | - |
| `rpc.clearPresence()` | Poof, presence gone |
| `rpc.stop()` | Clears the presence and closes the connection |
| `rpc.isConnected()` | `true` while we're connected to the discord client |
| `rpc.isRunning()` | `true` until you call `stop()` |
| `rpc.playing` | Simply returns (0) as a quick macro for setting the RPC |
| `rpc.listening` | Simply returns (2) as a quick macro for setting the RPC |
| `rpc.watching` | Simply returns (3) as a quick macro for setting the RPC |
| `rpc.competing` | Simply returns (5) as a quick macro for setting the RPC |

And if discord closes or restarts, don't worry, it retries every 2 seconds and puts your last presence right back :3  

# Yay! We finally got an even better version! :3  
We have activity types now!! click all the buttons and set all the activity types you want!!! :D  
Join and spectate events aren't hooked up to Carrot scripts yet, one day maybe...
