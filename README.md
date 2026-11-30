# Choir Fairy

Audio plugin by **Sylredhel** (Windows `VST3` / macOS Universal `VST3`, `AU`).

## 설치 방법 (Installation)

### Windows (`VST3`)
1. 압축을 푼 뒤 `Choir Fairy.vst3` 폴더를 아래 경로에 복사합니다.
   ```text
   C:\Program Files\Common Files\VST3\
   ```
2. DAW를 재실행하거나 플러그인을 다시 스캔합니다. (`ASIMORPH's Fellas -> Choir Fairy`)

### macOS (`VST3` / `AU` — Apple Silicon & Intel)
1. 압축을 푼 뒤 사용하는 포맷에 맞춰 아래 경로에 복사합니다. (`Cmd + Shift + G`)
   - **VST3:** `/Library/Audio/Plug-Ins/VST3/Choir Fairy.vst3`
   - **AU:** `/Library/Audio/Plug-Ins/Components/Choir Fairy.component`
2. 터미널(Terminal)에서 아래 명령어로 Gatekeeper 보안 격리를 해제합니다.
   ```bash
   sudo xattr -cr "/Library/Audio/Plug-Ins/VST3/Choir Fairy.vst3"
   sudo xattr -cr "/Library/Audio/Plug-Ins/Components/Choir Fairy.component"
   ```
   *(개인 폴더 `~/Library/...`에 설치한 경우 `sudo` 없이 `$HOME/Library/...` 경로로 실행)*
3. DAW를 재실행하고 플러그인을 다시 스캔합니다.
   - Logic Pro에서 AU가 바로 보이지 않으면 터미널에서 `killall -9 AudioComponentRegistrar` 실행 후 재시도하세요.
