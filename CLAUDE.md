# Notes for Claude

- Never name a variable `small`: Microsoft's header `rpcndr.h` turns the word into `char`, and the Windows build fails. The same goes for
  `hyper`, `near`, `far` and `interface`. The MinGW build on Linux does not catch `small`, so it only shows on GitHub.
