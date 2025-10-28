# MiniTar

A simplified implementation of the tar archiving utility in C. This program allows you to create and extract tar archives.

## Features

- Create tar archives from files
- Extract files from tar archives
- List contents of tar archives

## Building the Project

To build the project, run:

```bash
make
```

This will create the `minitar` executable.

## Usage

The program supports the following operations:

- Create an archive:
  ```bash
  ./minitar -c -f [archive-name.tar] [file1] [file2] ...
  ```

- Extract from an archive:
  ```bash
  ./minitar -x -f [archive-name.tar]
  ```

- List contents of an archive:
  ```bash
  ./minitar -t -f [archive-name.tar]
  ```

## Project Structure

- `minitar_main.c` - Main program entry point
- `minitar.c` - Core tar functionality implementation
- `minitar.h` - Header file with function declarations
- `file_list.c` - File list handling implementation
- `file_list.h` - File list data structures and declarations
- `Makefile` - Build configuration