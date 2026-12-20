# Third-party notices

This port's own code is written for this project. Some of it follows the documented behaviour of the project below, and the Windows program uses the libraries listed after it.

## AZHP, Americus Maximus

https://github.com/americusmaximus/AZHP

The renderer driver (src/thrash/thrash.c) follows AZHP's reimplementation of a THRASH driver module: entry points, state numbers, texture and vertex formats.

MIT License

Copyright (c) 2023 Americus Maximus

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

## Libraries of the Windows program

Used unmodified as DLLs from MSYS2 (UCRT64). A package that ships them must include their licence texts.

- SDL2.dll: sdl2-compat, https://github.com/libsdl-org/sdl2-compat (zlib licence)
- SDL3.dll: SDL 3, https://libsdl.org (zlib licence)
- libepoxy-0.dll: libepoxy, https://github.com/anholt/libepoxy (MIT licence)
- libwinpthread-1.dll: MinGW-w64 winpthreads, https://www.mingw-w64.org (MIT licence and ZPL 2.1)
- libiconv-2.dll: GNU libiconv, https://www.gnu.org/software/libiconv (used by SDL 3; LGPL 2.1 or later; it may be replaced with any compatible build)
