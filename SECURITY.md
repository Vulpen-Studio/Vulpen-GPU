# Security

## Reporting a vulnerability

Please report a vulnerability privately, not in a public issue, discussion or pull request: [open a private report](https://github.com/Vulpen-Studio/Vulpen-GPU/security/advisories/new). Only you and the maintainers can read it.

Please include:

- the version or commit, your operating system, and your GPU and its driver;
- the steps that show it, with the smallest project or file that does;
- what someone could do with it.

We confirm that we received your report within a week and keep you informed there. Once a fix is released, we publish an advisory that credits you, unless you prefer not to be named.

## Supported versions

Security fixes go into the latest [release](https://github.com/Vulpen-Studio/Vulpen-GPU/releases). An older version may receive a patch release as well, such as 0.3.1 for 0.3, but this is not guaranteed.

## Projects are programs

A Vulpen project holds C++ and shaders, which Vulpen builds and runs with your own rights and without a sandbox. A session log replayed with `--source` runs every line it holds. Open only projects and logs you trust, and read them first when they come from someone else.

A project that does harm through its own code is therefore not a vulnerability in Vulpen. These are examples of what is:

- a picture or mesh file that corrupts memory or runs code when Vulpen reads it;
- a command that changes or deletes files other than those it is meant to;
- an exported program that contains private files or data from the machine that built it;
- a way to change this repository, its workflows or its releases without permission.

For a crash or a GPU hang without such a risk, please use the [bug form](https://github.com/Vulpen-Studio/Vulpen-GPU/issues/new?template=bug.yml).

## Bundled libraries

Vulpen includes third-party libraries in [`src/external-libraries/`](src/external-libraries). If the vulnerability is in one of them, please report it to that project as well, and tell us so that we can update our copy.
