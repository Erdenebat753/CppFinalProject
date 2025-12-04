# 빠른 실행 예시

```
cd ./FinalProject/x64/Release
.\FinalProject.exe
```

# FinalProject Release 빌드 가이드 (MSVC / Qt 6.10.1)

## 1. 필수 설치

- Visual Studio 2022 (x64, MSVC v143).
- Qt 6.10.1 MSVC 2022 64-bit (필수: `Multimedia` + FFmpeg 모듈 포함).
  - Qt MaintenanceTool → Add or remove components → Qt 6.10.1 → MSVC 2022 64-bit → Multimedia 선택.

## 2. 환경 변수 설정 (PowerShell, VS 2022 x64 Native Tools Prompt 권장)

```powershell
$env:PATH = "C:\Qt\6.10.1\msvc2022_64\bin;" + $env:PATH
$env:QtMsBuild = "C:\Users\eegii\AppData\Local\QtMsBuild"  # 사용자 계정에 맞게 수정
```

## 3. Release 빌드

```powershell
MSBuild.exe .\FinalProject.sln `
  /p:Configuration=Release `
  /p:Platform=x64 `
  /p:QtInstall=6.10.1_msvc2022_64
```

## 4. Qt/QML 배포 (windeployqt)

- QML 루트(`FinalProject`)를 `--qmldir`로 지정해 QML 리소스를 함께 배포합니다.

```powershell
C:\Qt\6.10.1\msvc2022_64\bin\windeployqt.exe --force --release `
  --qmldir "C:\Users\eegii\FinalProject\FinalProject" `
  "C:\Users\eegii\FinalProject\FinalProject\x64\Release\FinalProject.exe"
```

- 배포 후 `FinalProject\x64\Release\qml\QtMultimedia` 폴더가 채워졌는지 확인하세요.

## 5. 데이터/미디어 경로

- 기본 SQLite: `FinalProject/data/streaming.db`
- 미디어 경로: `FinalProject/data/images`, `FinalProject/data/videos` (파일은 별도 제공). 배포 시 Release 폴더 근처에 동일 구조를 둡니다.

## 6. 실행

- Explorer에서 `FinalProject\x64\Release\FinalProject.exe` 더블클릭 실행.
- QtMultimedia 관련 오류가 나면:
  1. Qt Multimedia 모듈 설치 여부 확인
  2. `windeployqt --force`를 다시 실행

## 7. Qt 패키지 스냅샷

![alt text](image.png)
![alt text](image-1.png)
