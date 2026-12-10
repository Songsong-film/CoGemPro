# 설치 프로그램 코드 서명 (보안 경고 없애기)

설치 프로그램을 실행할 때 보안 경고가 뜨는 이유는 **서명되지 않은 파일**이기 때문입니다. 서명하려면 인증서가 필요하고, 이 인증서는 신원 확인을 거쳐 발급받는 유료 서비스라서 **제가 대신 만들 수 없습니다.** 인증서를 GitHub Secrets에 넣으면 `.github/workflows/build.yml` 이 자동으로 서명하도록 이미 준비해 두었습니다. Secrets가 없으면 지금처럼 서명 없이 빌드됩니다.

> 이 설정은 제가 실제 인증서로 시험해 보지 못했습니다. 일반적인 서명 절차대로 작성했으니, 첫 실행에서 오류가 나면 Actions 로그를 알려주세요.

## Windows (SmartScreen 경고)
1. **코드 서명 인증서(.pfx)** 를 발급받습니다. 종류에 따라 경고가 사라지는 시점이 다릅니다.
   - EV 인증서: 서명 직후부터 SmartScreen 경고가 거의 사라집니다.
   - 일반(OV) 인증서: 서명은 되지만, 다운로드 수가 쌓여 평판이 생길 때까지 경고가 남을 수 있습니다.
   - Azure의 서명 서비스(Trusted Signing, 이름이 바뀌었을 수 있음)도 선택지입니다. 이 워크플로는 .pfx 방식만 지원합니다.
2. .pfx를 base64로 변환합니다. PowerShell: `[Convert]::ToBase64String([IO.File]::ReadAllBytes("cert.pfx")) | Set-Clipboard`
3. 저장소 **Settings → Secrets and variables → Actions** 에 추가합니다.
   - `WIN_CERT_PFX_BASE64`: 위에서 복사한 값
   - `WIN_CERT_PASSWORD`: .pfx 비밀번호
4. 푸시하면 플러그인 파일(`.ofx`)과 설치 프로그램(`.exe`) 둘 다 SHA-256 + 타임스탬프로 서명됩니다.

## macOS (Gatekeeper 경고)
1. **Apple Developer Program**(유료)에 가입하고 인증서 두 개를 만듭니다: *Developer ID Application*, *Developer ID Installer*. 키체인 접근에서 두 인증서를 함께 선택해 **.p12 하나로 내보내면** 됩니다.
2. `base64 -i cert.p12 | pbcopy` 로 값을 복사합니다.
3. https://appleid.apple.com 에서 **앱 암호**를 만듭니다(공증용).
4. Secrets에 추가합니다.
   - `MAC_CERT_P12_BASE64`, `MAC_CERT_PASSWORD`: .p12 값과 비밀번호
   - `MAC_APP_IDENTITY`: `Developer ID Application: 이름 (팀ID)` (키체인 접근에 표시된 이름 그대로)
   - `MAC_INSTALLER_IDENTITY`: `Developer ID Installer: 이름 (팀ID)`
   - `APPLE_ID`, `APPLE_TEAM_ID`, `APPLE_APP_PASSWORD`: 공증(notarization)용
5. 푸시하면 플러그인 번들이 서명되고(`--options runtime`), `.pkg`가 서명 → 공증 → 스테이플까지 진행됩니다. 공증은 Apple 서버에서 몇 분 걸립니다.

## Linux
`.deb` 설치 시 Windows/macOS 같은 보안 경고는 없어서 서명 설정이 필요 없습니다.

## 직접 확인하는 방법
- Windows: 설치 파일 우클릭 → 속성 → **디지털 서명** 탭이 있어야 합니다.
- macOS: `pkgutil --check-signature CoGemPro-1.4.0.pkg`, `spctl -a -vv -t install CoGemPro-1.4.0.pkg`
