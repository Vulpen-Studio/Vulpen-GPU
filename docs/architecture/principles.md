# Principles

Principles are must-haves that leave room for interpretation; they may pull against each other. A design is made against the principles first, then checked against the [requirements](requirements.md). Code ported into the codebase is held to the same principles as new code.

**Numbering is priority: on conflict the lower ID wins.** Across sections, the section higher on this page wins. Three goals stand behind the order, in this order: reliable, performant, many systems.

**Only the Vulpen section is project-specific.** Its IDs all start with `V`. Delete it and the rest holds for any C++, Vulkan and GLSL project; general entries never refer to a `V` ID.

**An app keeps a page of its own.** An app built on the project may keep principles and requirements of its own in its folder. That page ranks below this page and the requirements: it only adds a must for its app, never loosens or repeats one here, and each requirement on it names the check that holds it. It cites only these pages and the app pages it links to, those of the apps it is built on, which rank above it. Nothing here cites it, and no code does but the tests that check it.

## Vulpen

### Core

- **V00** Vulpen's core language is the nodes and their connections, expressed in the manifest (`.vlp` file).
- **V01** Vulpen is fractal and extends itself from itself at the lowest possible abstraction level. Its own apps are views built from the parts and ports a person's view gets: nothing they use is closed to a person's.
- **V02** Vulpen uses recipes to allow instant deployment of combinations of premade nodes, which can be used and modified as if they were made by hand.
- **V03** A view is a project, not a window: one manifest and a folder per node, holding its own copy of every recipe dropped into it. It loads, runs and moves as a whole, and a later edit of a library recipe reaches it only when the view asks for it. A copy records the recipe and the fingerprint of what it copied (`recipe = name@print`), and a copy whose files no longer match it is named as its view loads: one changed on purpose becomes the view's own recipe, never a library copy that differs unseen. A view names the views it hosts, so views are fractal too (V01).
- **V04** The manifest language stays small and closed: a few words, each with a closed set of values. A new word needs a job no existing word can do.

### Architecture

- **V05 Features are recipes.** Vulpen itself only offers general ports (input, commands such as graph edits, file access) and Vulkan's features (a format, a pipeline state): it never gains a capability. When a recipe needs something, a setting comes before a mechanism: a param on a part first, then a part, then a general port, never the feature.
- **V06 Every action is a command.** Vulpen offers one command port that every front end uses: the CLI and the GUIs are recipes on it, scripts and agents send it text, and none has a private way in. Every command has a text form, so anything a GUI does can also be typed or scripted. Commands stay few: a variant of a command is an option of it, as `quit force`, never a command of its own. A GUI labels each action with the words of the line it sends, so using it teaches the terminal; where a label would read unclear, the command changes, not the label. A tab reads what it shows, as a file's name, or a conversation's number and title, `#31 docking`; a press on it still sends its line, `ai #31`. A typed line meets every rule its GUI applies: the command holds the rule, not the GUI.
- **V07 Headless is first-class.** Everything runs without a window or display: batch compute on HPC nodes and servers, and tests, scripts and agents driving Vulpen. A window is one output next to files and streams, never a precondition.
- **V08 Replayable.** A session is its command log: replaying the log headless rebuilds the same graph and, with C01, the same output. A bug report, a test and an HPC job all become a log file, and undo comes for free.
- **V09** A node's log level applies to it and everything nested under it; a setting nested deeper only raises it, never lowers it, and none means the process level. This keeps C09's quiet default usable in a large graph.

### Vulkan

- **V10** Barriers come from the graph: each node declares what it reads and writes, and Vulpen places the barriers. V00 already knows the edges, and hand-placed barriers are the most common Vulkan bug.

### Recipes

- **V11 Recipes grow by addition.** In the library, a bigger recipe uses smaller ones and connects them; it never copies their code, or uses a bigger one and removes nodes. Two recipes share only the contract on the connection between them, a GLSL struct for data on the GPU or a C++ header for data between C++ nodes, and shared code for a job too small to be a node, so every recipe stays whole on its own, any recipe that honors the same contracts can replace it, and a fix to a part or to shared code reaches every library recipe built on it. A command's usage is such a contract too: a recipe knows another only by these, and by the names a param its host sets gives it, never by the names of another's nodes or params written into its code.

## Architecture

- **A00 Human agency.** A person oversees and steers the code: the modules, and which includes which, fit on one page; every change is small enough to read before it lands; tools and agents propose while a human decides, above all on structure (a new module or include edge). Code grown faster than it is read ends up steered by nobody.
- **A01 One owner.** Every resource has exactly one owner; everyone else borrows. A thread is no second owner: what a module does on another thread reaches the rest only as a result it hands over.
- **A02 Fail early and loud.** A mistake surfaces at load or build, naming its cause: an unknown key, a setting nothing reads, a declared contract nothing fulfils. Nothing parses and is then ignored.
- **A03 Runs for years.** Memory stays bounded and nothing leaks, and a long soak run proves both, so the code can grow into a safety-critical system.
- **A04 The bootstrap stays tiny.** `main()` is at most 30 lines and only wires modules together; all behaviour lives in the modules, where tests and other programs can reach it.
- **A05 Fit the architecture in place.** New or important code is shaped to attach at the seams that already exist and to use the modules, ports and types already there, never to grow a parallel path beside them. When it cannot fit, the architecture changes first, as its own step (A00), and the code then lands on it: the cleaner architecture wins over the cheaper build. Code that fits reads like the rest, and the one-page map stays true.
- **A06 Includes flow.** The include graph is layered, so a change flows one way through it. No file is both included by many files and includes many itself: that hub turns a flow into a web. Wide fan-out belongs at the top, and wide fan-in at the bottom.
- **A07 What comes from elsewhere is a program.** A project, a script and an agent's line run with the person's rights. One runs only when the person named it, and the program says what it will build or start where a person would not expect it.
- **A08 What is built on it keeps working.** A change keeps what a person's project touches as it was, wherever it reasonably can. Work made on a base that shifts under it is lost, and with it the reason to build there.

## Coding

- **C00** Build minimalistic: features are only added if used.
- **C01** Deterministic: the same input gives the same output. Time and randomness are inputs too: what a replay compares takes its time from the frame count and its seeds from settings, never from the wall clock or a random device.
- **C02** A single source of truth for all data structures, constants and paths. A constant both a shader and the CPU use is defined once, in a file both include.
- **C03** Optimize for runtime performance; measure before and after.
- **C04** Minimize LOC (lines of code): of the implementations that meet the other principles, the shortest.
- **C05** Build modular: a module is self-contained, so it can be replaced or moved whole.
- **C06** Reuse existing code before extending existing code to fit more use cases, before writing new code.
- **C07** Comments describe only the why (why here, why this order, why at all), not what happens below. If the syntax explains it, leave them out. Write them in short sentences, one idea each. A class comment says what the class is for in a few lines; what the code does is said once, where it does it.
- **C08** If applicable for the scope, follow MVC.
- **C09** Detailed logging based on a log level enumeration: quiet by default.
- **C10** Build for as many physical systems as we can manage, including Raspberry Pi and Steam Deck. Exception: a system that lacks a feature the Vulkan floor requires (RVK01), such as Raspberry Pi without descriptor indexing, is supported only once a fallback tier exists; the design keeps that tier possible.
- **C11** Optimize for long-term programming language support: standard features over extensions.
- **C12** Descriptive names; short math locals (`uv`, `n`, `idx`) are fine.
- **C13** No mutable globals or singletons: state has an owner (A01) and reaches code through parameters. This avoids static-init order problems across modules and lets tests run in parallel.
- **C14** No magic numbers: every constant and tunable has a name and one definition, never a bare literal in code.

### C++

- **CPP01** Modern C++.
- **CPP02** `std::uint_fast*_t` / `std::int_fast*_t` for CPU-only locals when relevant. Never in GPU-visible types: their size varies per platform.
- **CPP03** Templates when efficient and applicable in versatility
- **CPP04** Polymorphism when applicable; inheritance at most two levels deep.
- **CPP05** Functions aim for ~30 lines; past that, split off a function. Exception: a Vulkan create-info and the structs it points to (a pipeline's stage and state structs, a render pass's attachments and subpasses) are filled in one function, so every pointer is still valid at the `vkCreate*` call.
- **CPP06** Const by default; `constexpr` where it moves work to compile time.
- **CPP07** Private first.
- **CPP08** Pass by reference unless small or the reference could dangle.
- **CPP09** RAII: the owner's destructor releases the resource.
- **CPP10** No heap allocation on the hot path.
- **CPP11** Vulkan structs are filled with designated initializers (`.sType = …, .size = …`); fields left out are zero. This keeps CPP05's exception blocks flat and shaped like the spec.
- **CPP12** A file stays small enough to read whole (about 1000 lines), a shader too, and so does a class whose code is split over several files; a longer one says why at its top, naming the jobs it holds.
- **CPP13** A header includes less than its `.cpp`. It only declares what it borrows by reference or pointer, keeps what it owns but its users never touch behind a pointer (pimpl), and leaves the includes to the `.cpp`. A header-to-header edge costs the included header's whole include tree, in every file that includes the header; a `.cpp`-to-header edge costs one file.

### GLSL

- **GLSL01** Shared code comes from shared includes, never copy-paste.
- **GLSL02** No undefined or vendor-dependent behavior (derivatives in non-uniform control flow, uninitialized reads, out-of-range indices), so every GPU gives the same result. Lavapipe goldens hide undefined behavior that other vendors expose.
- **GLSL03 We stay with GLSL and carry our share of it.** A language lasts as long as its users mend it.

### Vulkan

- **VK01** Render passes, not dynamic rendering: they work on Vulkan 1.1 and suit tile-based GPUs.
- **VK02** No stalls in the frame loop: the CPU waits only on the frame's fence.
- **VK03** Data stays on the GPU whenever possible: the CPU schedules, and readbacks are explicit and asynchronous. The bus to the GPU is the bottleneck, most of all on HPC.
- **VK04** Vulkan is the native language: where Vulkan already names a thing, use that name (`index_count`, `instance_count`, `VkFormat` names), never a synonym.
