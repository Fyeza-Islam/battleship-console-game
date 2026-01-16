# Battleship Console Game (C)

This repository contains a **console-based Battleship game written in C**.  
The game supports both **single-player mode (player vs computer)** and **two-player mode over a network (client/server)** using TCP sockets.

The project focuses on low-level programming concepts such as **memory management, game state handling, input validation, and socket-based networking**.

---

## Game Overview

- **Language:** C  
- **Platform:** Terminal / Console  
- **Board Size:** 10 × 10  
- **Game Modes:**
  - Single-player (Player vs Computer)
  - Two-player (Networked Client/Server)

---

## Features

- Classic Battleship gameplay
- Interactive ship placement
- Turn-based firing system
- Computer opponent with random ship placement and targeting
- Two-player online mode using TCP sockets
- Clear board visualization in the terminal
- Robust input validation and error handling

---

## Board Representation

- Left board: **Your ships**
- Right board: **Your shots at the enemy**

### Symbols
- `.` → Empty / Untried
- `C` → Carrier
- `B` → Battleship
- `R` → Cruiser
- `S` → Submarine
- `D` → Destroyer
- `X` → Hit / Destroyed
- `O` → Miss

---

## Ship Types

| Ship        | Size |
|------------|------|
| Carrier    | 5    |
| Battleship | 4    |
| Cruiser    | 3    |
| Submarine  | 2    |
| Destroyer  | 1    |

---

## How the Game Works

1. The player places ships on a 10×10 grid.
2. The game starts once ship placement is complete.
3. Players take turns firing at coordinates (e.g., `A5`).
4. The game ends when one side’s ships are completely destroyed.

---

## Single-Player Mode

- Computer ships are placed randomly.
- Computer selects random untried positions when firing.
- The game continues until either the player or the computer wins.

---

## Two-Player (Networked) Mode

- Uses **TCP sockets** for communication.
- One player runs as the **server**, the other as the **client**.
- Server always goes first.
- Players exchange shot coordinates and results over the network.
- Victory is communicated via a special network signal.

---

## Compilation

Use `gcc` to compile the game:

```bash
gcc battleship.c -o battleship
