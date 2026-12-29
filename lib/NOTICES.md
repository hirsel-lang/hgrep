# Third-party notices

The original Hirsel source in `hirsel.ai/hgrep` is licensed under the MIT license.

## tree-sitter

- **Upstream:** https://github.com/tree-sitter/tree-sitter
- **Revision:** `v0.25.10` (`da6fe9beb4f7f67beb75914ca8e0d48ae48d6406`)
- **Files:** `syntax/changes.hirsel`, `syntax/grammar.hirsel`, `syntax/lexer.hirsel`, `syntax/node.hirsel`, `syntax/parser.hirsel`, `syntax/stack.hirsel`, `syntax/tree.hirsel`, and `exprcfg.hirsel`
- **Status:** Changed — GLR incremental parser and error recovery ported to Hirsel (`syntax/*.hirsel`), and parse tables in `exprcfg.hirsel` emitted from `tree-sitter generate --abi 15`.
- **License:** MIT

```text
The MIT License (MIT)

Copyright (c) 2018-2024 Max Brunsfeld

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```
