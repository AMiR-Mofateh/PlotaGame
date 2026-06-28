# 🎮 PlotaGame: Advanced Multiplayer Board Game Hub

[![C++](https://img.shields.io/badge/Language-C%2B%2B-blue?style=for-the-badge&logo=c%2B%2B)](https://isocpp.org/)
[![Qt Framework](https://img.shields.io/badge/Framework-Qt-green?style=for-the-badge&logo=qt)](https://www.qt.io/)
[![Status](https://img.shields.io/badge/Status-Stable-success?style=for-the-badge)](https://github.com/AMiR-Mofateh/PlotaGame)

**PlotaGame** is a high-performance, real-time multiplayer board game platform. Engineered with a robust **Client-Server architecture** using C++ and the Qt framework, it brings classic tabletop strategy to the digital world with seamless synchronization and strict rule enforcement.

---

## 🚀 Key Features

- **🌐 Real-Time Networking:** Low-latency socket communication for synchronized gameplay between two players.
- **🛡️ Rule Engine:** Server-side validation for moves to ensure zero overlapping and strict adherence to game mechanics.
- **🎨 Modern UI:** A clean, responsive interface built with Qt Widgets, providing an immersive player experience.
- **⏱️ Timed Turns:** Optional time-limit mechanics to add competitive pressure to each move.
- **🔄 Simultaneous Sync:** Moves are broadcasted and rendered for both players instantly.

---

## 🎮 Implemented Games

The hub currently features two classic strategy games, each with full move validation and win/loss detection:

1. **⚪ Othello (Reversi):** A deep strategy game focused on outflanking your opponent and flipping their pieces.
2. **🔴 Connect Four:** The classic vertical strategy game where players race to line up four tokens.

---

## 🛠 Technologies & Architecture

### Tech Stack
- **Language:** C++ (Standard 17/20)
- **Framework:** Qt 6.x / Qt Widgets
- **Networking:** TCP/IP Sockets (Real-time communication)
- **UI:** Custom Stylesheets (QSS) for a modern dark-themed aesthetic.

### System Architecture
The project follows a decoupled **Client-Server** model:
- **Client Side:** Handles the UI rendering, user interaction, and sending move requests.
- **Server Side:** Manages game rooms, move validation, turn management, and state synchronization.
- **Game Logic:** Modular C++ classes for each game's rules, ensuring the server remains the single source of truth.

---

## 🔧 Installation & Running

### Prerequisites
- [Qt Creator](https://www.qt.io/download) (Recommended)
- A compatible C++ compiler (MSVC, MinGW, or GCC)
- Git
