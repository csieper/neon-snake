\# Neon Snake



\*\*Version:\*\* v0  

\*\*Status:\*\* Initial Version  

\*\*Language:\*\* C  

\*\*Standard:\*\* C11  

\*\*Graphics Library:\*\* Raylib



\# English



\## 1. Project Overview



Neon Snake is a C-based Snake game developed using the Raylib graphics library. This project features modular programming, dynamic memory allocation, AI pathfinding, multiple game levels, and booster systems.



\## 2. Implemented Features



\### 2.1 Memory Management

\- No global variables are used.

\- Game states are centrally managed through the `GameState` structure.

\- Modules communicate and modify states through pointers.

\- Dynamic 2D map allocation using `malloc`, `calloc`, and `free`.

\- Allocation failures are handled with proper memory cleanup.

\- The map supports user-defined dimensions with a minimum size of 5 × 5.



\### 2.2 AI Algorithms

\- Breadth-First Search (BFS) using a Queue for pathfinding.

\- Flood Fill to evaluate connected free spaces.

\- AI evaluates available space to reduce the risk of entering dead ends.



\### 2.3 Game Systems

\- Three game levels with different obstacles and progression.

\- Random food and obstacle generation.

\- Three types of boosters:

&#x20; - \*\*Speed Booster:\*\* Increases movement speed and provides a score bonus.

&#x20; - \*\*Size Reducer:\*\* Reduces the snake's length.

&#x20; - \*\*Extra Life:\*\* Grants an additional life and supports temporary invincibility after respawning.



\### 2.4 Code Architecture

\- Modular source code organized into `src/` and `include/`.

\- C11 compilation with `-Wall` and `-Wextra` warning flags.

\- Makefile-based build configuration.



\## 3. Known Issues and Limitations



1\. \*\*Snake Collision Rules:\*\* Player and AI collision rules need further refinement, especially for length-based elimination and tie situations.

2\. \*\*Map Size Input:\*\* The map size selection interface could provide clearer input and confirmation feedback.

3\. \*\*Audio Assets:\*\* Background music and sound effects require the corresponding files in `assets/`. Missing files result in silent fallback.

4\. \*\*Source Verification:\*\* `src/snake.c` needs a complete rebuild and verification to ensure the source file is intact.



\## 4. Build and Run



Build instructions and dependency setup will be documented after the build environment is finalized.



\## 5. Controls



To be documented.



\## 6. Team Members and Contributions



To be completed by the project team.



\---



\# 繁體中文



\## 一、專案介紹



Neon Snake 是一款使用 C 語言與 Raylib 圖形函式庫開發的貪食蛇遊戲。專案結合模組化程式設計、動態記憶體配置、AI 尋路、多關卡設計與道具系統。



\## 二、已實作功能



\### 2.1 記憶體管理

\- 不使用全域變數。

\- 透過 `GameState` 結構集中管理遊戲狀態。

\- 各模組透過指標傳遞與修改資料。

\- 使用 `malloc`、`calloc`、`free` 動態配置與釋放二維地圖。

\- 配置失敗時具備記憶體回滾與釋放機制。

\- 支援玩家自訂地圖尺寸，最小為 5 × 5。



\### 2.2 AI 演算法

\- 使用 Queue 實作廣度優先搜尋（BFS），進行路徑搜尋。

\- 使用 Flood Fill 計算可連通的空格數量。

\- AI 會評估可移動空間，降低進入死胡同的風險。



\### 2.3 遊戲系統

\- 三個遊戲關卡，具有不同的障礙物與關卡進度。

\- 隨機生成食物與障礙物。

\- 三種增益道具：

&#x20; - \*\*加速道具（Speed Booster）：\*\* 提升移動速度並增加分數加成。

&#x20; - \*\*縮小道具（Size Reducer）：\*\* 減少蛇的長度。

&#x20; - \*\*額外生命（Extra Life）：\*\* 增加生命次數，並支援重生後的短暫無敵效果。



\### 2.4 程式架構

\- 採用模組化設計，將程式碼分為 `src/` 與 `include/`。

\- 使用 C11 標準及 `-Wall`、`-Wextra` 編譯警告選項。

\- 使用 Makefile 管理建置流程。



\## 三、尚未完全到位或需要補齊的部分



1\. \*\*蛇與蛇的碰撞規則：\*\* 玩家與 AI 的碰撞判定仍需完善，尤其是依照蛇長決定淘汰結果，以及長度相同時的處理方式。

2\. \*\*地圖尺寸輸入介面：\*\* 目前的尺寸選擇方式仍可改善，增加更清楚的輸入與確認提示。

3\. \*\*音效素材：\*\* 背景音樂與音效需要在 `assets/` 中放入對應檔案；若素材缺失，遊戲會以靜音方式執行。

4\. \*\*原始碼完整性確認：\*\* 需要重新完整編譯，確認 `src/snake.c` 等原始碼沒有截斷或語法、連結錯誤。



\## 四、編譯與執行



待建置環境與相依函式庫確認後，補上完整編譯及執行說明。



\## 五、遊戲操作



待補充。



\## 六、組員與工作分配



待專案團隊確認後補上。

