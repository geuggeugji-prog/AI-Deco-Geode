AI Deco - Geode Android 64-bit build

이 프로젝트는 Geometry Dash 2.2081용 Geode 모드 소스입니다.
현재 이 패키지는 Android 64비트 빌드를 생성하도록 GitHub Actions가 설정되어 있습니다.

빌드 결과 받기
1. 이 ZIP을 풀고 안의 파일과 폴더(src, .github, mod.json, CMakeLists.txt)를
   새 GitHub 저장소의 최상위에 업로드합니다.
2. 저장소의 Actions 탭에서 'Build AI Deco (Android 64-bit)' 실행을 확인합니다.
   처음 업로드하면 자동으로 빌드가 시작됩니다.
3. 빌드가 성공하면 실행 기록 아래 Artifacts에서
   'AI-Deco-Android64'를 내려받습니다.
4. ZIP을 풀어 나온 .geode 파일을 Geode Launcher의 모드 설치 기능으로 설치합니다.

AI 기능
- 현재 소스는 Anthropic Claude Messages API를 사용합니다.
- 게임 내 Geode 모드 설정에서 Anthropic API 키를 입력해야 AI 테마 생성이 작동합니다.
- 기본 모델: claude-haiku-5-5
- 프리셋(Blood / Neon / Void)은 API 키 없이 사용할 수 있습니다.

중요
- 이 ZIP은 빌드 설정을 정리한 소스 패키지이며, 컴파일된 .geode 파일이 아닙니다.
- 이 실행 환경에는 Geode SDK/Android NDK 빌드 도구가 설치되어 있지 않아
  여기서 실제 컴파일 및 게임 실행 검증은 하지 못했습니다.
- AI 테마 생성은 현재 색상 테마를 선택해 기존 오브젝트에 장식 레이어를 추가하는
  기능입니다. 완전 자동으로 맵 전체를 새로 설계하는 기능은 아닙니다.
