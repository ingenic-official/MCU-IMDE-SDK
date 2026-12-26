# Porting Notes

English | [中文](README.md)
The QWen SDK can be ported to other projects through static linking or embedded as source code. The static library build commands are described below.

## Build commands

The SDK is built with `make <platform> <package-mode>`.

### Package modes

1. Package mode `0`: for example, `make mac 0`. This mode does not package; all generated library files are placed in the corresponding `build` directory.
2. Package mode `core`: for example, `make mac core`. This mode packages only the core component and its related header files.
3. Package mode `rel`: for example, `make mac rel`. This mode packages all components and header files.
4. Package mode `test`: for example, `make mac test`. This mode packages the components and header files required for testing.
