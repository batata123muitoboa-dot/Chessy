# <div align="center">Chessy 1.1</div>

<p align="center">
  A lightweight chess engine written in C++20, with an estimated playing strength of 1800–2200 Elo.
</p>

## Build & Run

**Requirements:** CMake `>= 3.20` and a C++20 compiler (`g++` or `clang++`).

```bash
git clone https://github.com/batata123muitoboa-dot/Chessy.git
cd Chessy
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
```

## Usage

### Terminal Chess (Player vs Player)

```bash
./build/chessy
```

### Player vs AI

```bash
./build/chessy --mode automated --elo 600
```

### Play as Black against the AI

```bash
./build/chessy --mode automated --ai white --elo 800
```

### AI vs AI

```bash
./build/chessy --mode ai-vs-ai --depth 4
```

### External GUI / UI Support

Chessy supports external interfaces through standard protocols:

```bash
./build/chessy --mode uci
./build/chessy --mode api
```

- **UCI:** Standard Universal Chess Interface protocol.
- **API:** JSON Lines protocol over stdin/stdout.

An example fully working interface is [Chessy-UI](https://github.com/batata123muitoboa-dot/Chessy-UI).
