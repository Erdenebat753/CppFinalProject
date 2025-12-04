# 프로젝트 전체 구조 설명 

이 문서는 저장소를 수정하지 않고 프로젝트의 백엔드 C++ 클래스, QML 페이지, 데이터 흐름을 상세히 설명합니다.

## 런타임 진입·로깅
- `main.cpp`: `QGuiApplication` + `QQmlApplicationEngine` 초기화, 스타일은 Fusion 고정. `logMessage` 핸들러가 모든 Qt 로그를 `debug.log`에 기록하고 경고/치명 로그를 stderr로 복사. `Backend backend(Backend::createSqlProvider())` 생성 후 `reload()`로 캐시를 채우고, QML 컨텍스트에 `backend`로 노출. 루트 QML(`qrc:/qt/qml/finalproject/main.qml`) 로드 실패 시 -1 반환.

## 공통 유틸리티
- `shared/DatabaseUtils.{h,cpp}`: 프로젝트 루트 탐색(`findProjectRoot`), SQLite 파일/이미지/비디오 경로 제공, 스토리지 디렉터리 생성, DB 연결(`openDatabase`) 관리. 마이그레이션으로 `titles` 메타데이터 컬럼, `profiles.is_active`, `users.active_profile_id`, `media_files` 트레일러 컬럼, `episodes` 테이블을 보장. `toFileUrl`로 상대경로를 로컬 파일 URL로 변환.

## 도메인 모델·데이터 공급
- `core/MediaModels.h` + `core/DataProvider.h`: QML에 노출되는 DTO(`MediaItem`, `MediaCategory`)와 DB Raw 모델(`RawMediaItem`, `CategoryWithItems`) 정의. `IDataProvider`는 `fetchFeatured`, `fetchCategories`만 요구.
- `backend/Backend.cpp`의 `QtSqlDataProvider`: SQLite에서 히어로 타이틀과 장르별 아이템을 읽어 `RawMediaItem`을 반환. 경로는 `DatabaseUtils::toFileUrl`로 변환.

## 인증 계층
- `core/AuthRepository.h`: 사용자 조회/생성/관리자 보장 인터페이스.
- `QtAuthRepository`: SQLite 구현. `ensureRoleColumn`으로 `users.role` 컬럼이 없으면 추가, `ensureAdminUser("admin","admin1234")`로 기본 관리자 생성. 이메일+패스워드 평문 매칭.
- `core/AuthService`: 필수 입력 확인, 회원가입 시 비밀번호 일치 검사, 저장소 호출 후 `AuthResult` 반환.

## 카탈로그·스트리밍
- `core/StreamingService`: `IDataProvider`로부터 장르/아이템을 로드해 메모리 캐시에 저장. 상영시간 분 단위를 `xh ym` 형식으로 포맷.
- `models/StreamingDataModel`: QML 초기 버전용 별도 모델. SQLite를 직접 읽어 `QVector`로 동일 역할 수행.

## 검색·추천·기록
- `core/SearchService`: `search_history` 테이블 보장, 검색어 저장(`recordSearch`), 이메일→userId→active profile 해석. 최근 검색/시청/마이리스트 키워드로 LIKE 검색(`fetchTitlesByKeywords`), 없으면 최신 타이틀 반환. duration 포맷에 깨진 문자열(`"КІ?"`)이 섞여 UI에 노이즈 가능.
- `core/RecommendationService`: 활성 프로필 기준으로 `search_history`, `watch_history`, `my_list`에서 키워드를 모아 LIKE 검색. 키워드 없으면 최신 타이틀.
- `core/PlaybackService`: 이메일로 사용자/프로필을 찾거나 없으면 생성 후 `watch_history`에 UPSERT. 최근 기록을 썸네일·진행 위치와 함께 반환.
- `core/SubscriptionService`: 구독 플랜 시드/목록, 구독/해지 처리. 구독 시 기존 구독 비활성화 후 새 구독 추가, 플랜 최대 프로필 수만큼 오래된 순서로 활성화(`enforceProfileLimit`). 해지 시 모든 프로필 비활성.

## 백엔드 오케스트레이션 (`backend/Backend.{h,cpp}`)
- 필드: `StreamingService`, `AuthService`, `SearchService`, `SubscriptionService`, `PlaybackService`, `RecommendationService`, `QNetworkAccessManager`, OpenAI 키 저장 문자열.
- 보조: `copyMediaFile`(로컬/URL 파일을 data/images|videos에 타임스탬프 복사 후 상대경로 반환), `activeProfileIdForUser`(DB에서 활성 프로필 계산·저장), `loadApiKey`(`config.json`에서 OpenAI 키 읽기).
- 주 메서드:
  - 데이터/표시: `reload()`→`StreamingService::reload()` 후 `dataChanged` 신호. `heroItem()`, `categories()`.
  - 인증: `authenticate(mode, role, identifier, password, confirmPassword)`→`AuthService`. `listUsers()`는 관리자 사용자 목록.
  - 콘텐츠: `listGenres()`, `addGenre(name)`. `addMovie(...)`는 타이틀/장르 연결, 썸네일·비디오를 로컬에 복사 후 DB 저장, 캐시 갱신.
  - 프로필/계정: `userProfile(identifier)`로 사용자 기본정보, 활성 프로필 ID, 구독, 프로필 목록, 시청 기록, 마이리스트, 카운트 요약을 한번에 반환. `setActiveProfile(...)`, `saveProfile(...)`(프로필 한도 검사 및 활성화 재정렬).
  - 시청/마이리스트: `addToMyList(...)`, `logPlayback(...)`(간단 삽입 기록).
  - 구독/결제: `listPlans()`, `subscribePlan(...)`, `unsubscribePlan(...)`(SubscriptionService 로직과 중복). `recordPayment(...)`는 데모용 성공 메시지 반환만 수행.
  - 검색/추천: `recordSearch(...)`→SearchService, `listRecommendations(...)`→RecommendationService.
  - GPT 추천: `recommendMovies(userText)`에서 DB 후보를 JSON으로 만들고 OpenAI Chat Completions(`gpt-4o-mini`) 호출. 응답 JSON 배열(id, reason)을 파싱해 순서 유지, 실패 시 최신작 대체. 키는 `config.json`에서 찾지 못하면 로컬 추천만 수행.
  - 에피소드: `listEpisodes(seriesId)`로 시즌/에피소드 정보 반환.

## QML UI 구조·호출 지점 (`main.qml`, `qml/`)
- 전역 상태: 인증 여부, 역할, 활성 페이지, 사용자 이메일, 전체 화면 플레이어 표시/URL, 구독 프롬프트, 검색 결과 등.
- 네비게이션: `NavigationBar.qml`이 페이지 전환·검색 요청·관리자 진입·채팅 진입을 제어.
- 재생 흐름(`Window.handlePlay`): URL 없으면 테스트 비디오로 대체→미인증 시 바로 재생→인증된 경우 `backend.userProfile`로 구독 여부 확인, 활성 구독이면 `backend.logPlayback` 후 재생, 미구독이면 `showSubPrompt`로 구독 안내.
- 페이지별 주요 백엔드 호출:
  - `LoginPage.qml`: `backend.authenticate` 호출, 성공 시 부모(Window)에 로그인 성공 콜백.
  - `HomePage/MoviesPage/SeriesPage`: `heroItem`, `categories` 바인딩, 재생 버튼은 상위 `handlePlay`.
  - `MyListPage.qml`: 마이리스트 표시, 추가 시 `backend.addToMyList`.
  - `ProfilePage.qml`: `backend.userProfile`로 데이터 로드, `saveProfile`, `setActiveProfile`, `listPlans`, `subscribePlan`, `unsubscribePlan` 사용.
  - `AdminPage.qml`: `listGenres`, `addGenre`, `addMovie`, `listUsers` 사용. 파일 선택은 `Platform.FileDialog`.
  - `ChatPage.qml`: 사용자 프롬프트를 `backend.recommendMovies`로 전송해 GPT 추천 결과/이유 표시, 재생 버튼은 `handlePlay`.
  - `SearchPage.qml`: `NavigationBar`에서 전달된 텍스트로 로컬 캐시(`backend.categories`) 기반 클라이언트 필터링 후 표시.
  - 공통 컴포넌트: `HeroBanner`, `MediaCard`, `StyledButton`, `TrailerPlayer`, `SubscriptionOverlay` 등은 `backend`의 데이터(썸네일/동영상 URL, 색상, 제목 등)를 바인딩해 렌더링.

## 데이터 및 외부 스크립트
- `data/streaming.db`: 모든 콘텐츠, 사용자, 프로필, 구독, 기록, 에피소드 정보를 담는 SQLite.
- `data/tmdb_movies.py`, `data/tmdb_series.py`: TMDB API(하드코딩된 `TMDB_API_KEY`)로 영화/시리즈를 불러와 DB를 채우고 이미지/비디오 파일을 다운로드(로컬 저장). 키 노출로 보안 위험.
- `data/images`, `data/videos`: 로컬 미디어 자산 저장소. `copyMediaFile`이 업로드 파일을 여기로 복사 후 DB에는 상대경로를 기록.

## 주의할 부분
- 검색/추천 서비스 일부 duration 포맷에 깨진 문자열(`"КІ?"`)이 있어 UI에 노이즈가 발생할 수 있음.
- OpenAI 키는 `FinalProject/config.json`에 평문 저장; 없으면 GPT 호출이 생략되고 로컬 추천만 수행.
- `QtAuthRepository`가 관리자 기본 계정을 강제로 만들고 비밀번호를 평문 저장하므로 실제 서비스에는 부적합.
- `Backend::recordPayment`는 DB에 기록하지 않는 데모용 메서드.


## 추가 심화: 클래스 연결도와 실제 호출 흐름
1) **데이터 로딩 경로**: `main.cpp` → `Backend::reload` → `StreamingService::reload` → `QtSqlDataProvider::fetchCategories/fetchFeatured` → 캐시 → QML(`heroItem`, `categories`) 바인딩.
2) **인증/권한**: `LoginPage` → `backend.authenticate` → `AuthService` → `QtAuthRepository` → 성공 시 Window 상태(역할·이메일·인증 플래그) 업데이트 → 네비게이션/페이지 표시 제어.
3) **콘텐츠 작성(Admin)**: `AdminPage` → `backend.addMovie` → `DatabaseUtils::ensureStorageDirectories` → `copyMediaFile`로 썸네일/비디오 복사 → `titles/title_genres/media_files` INSERT → `StreamingService.reload`로 캐시 갱신 → `dataChanged` 신호로 QML 리프레시.
4) **프로필·구독**: `ProfilePage` → `backend.userProfile` (users, profiles, subscriptions, history, myList 동시 조회) → UI 표시. 구독 변경은 `subscribePlan/unsubscribePlan` 호출 → `SubscriptionService`가 `user_subscriptions`와 프로필 활성화 개수를 정리.
5) **시청 기록**: `Home/Movies/Series/Chat/Search` 등에서 재생 버튼 → `Window.handlePlay` → 구독 확인 후 `backend.logPlayback` → `watch_history` 기록. `PlaybackService::recentWatchHistory`는 프로필 기준 최근 시청 목록을 반환.
6) **검색/추천**: (a) 사용자가 검색어를 입력하면 클라이언트 측 필터링으로 `SearchPage` 표시, DB 기록을 남기려면 별도로 `backend.recordSearch`를 호출 가능. (b) 추천은 `RecommendationService`가 `search_history`·`watch_history`·`my_list` 키워드를 모아 LIKE 검색. (c) GPT 기반 추천은 `backend.recommendMovies`에서 DB 후보 → OpenAI 호출 → 이유 포함 리스트 반환.

## 호출 흐름 예시: 재생 시나리오
1. 사용자가 카드/리스트에서 재생 클릭 → `Window.handlePlay(url, title)`.
2. URL 비어 있으면 로컬 테스트 비디오로 대체.
3. 미인증 시 바로 전체 화면 플레이어를 띄우고 재생.
4. 인증된 경우 `backend.userProfile(email)`로 구독 활성 여부와 활성 프로필 확인.
5. 활성 구독이면 `backend.logPlayback(email, title, 0, false)`로 기록 후 `Video` 컴포넌트 재생.
6. 구독이 없으면 `showSubPrompt` 오버레이를 띄워 프로필/구독 페이지로 유도. 구독 후 다시 재생 시 4~5단계를 반복.

---

# C++/H 파일별 세부 클래스·구조체 설명

## core 계층
- `MediaModels.h` (core):
  - `MediaItem`: id/type/title/genre/duration/rating/description/accentColor/thumbnailUrl/videoUrl/trailerUrl 문자열을 담는 DTO. QML에서 바로 사용.
  - `MediaCategory`: name과 `std::vector<MediaItem>`을 묶은 단순 컨테이너.
- `DataProvider.h`:
  - `RawMediaItem`: DB 레코드 그대로 (durationMinutes, rating 등) 보관.
  - `RawCategory`: id/name 최소 정보.
  - `CategoryWithItems`: 장르 + `RawMediaItem` 목록.
  - `IDataProvider` 인터페이스: `fetchFeatured()`, `fetchCategories()`만 요구.
- `StreamingService.{h,cpp}`:
  - 생성 시 `IDataProvider` 주입. `reload()`가 호출되면 provider에서 장르/작품을 읽어 `MediaItem`으로 변환해 캐시(`m_categories`, `m_featured`)를 채움. featured가 없으면 첫 카테고리 첫 아이템을 히어로로 대체.
  - `formatDuration(int minutes)`: 0 이하면 빈 문자열, 60분 이상이면 `xh ym`, 아니면 `Xm`.
- `AuthRepository.h`:
  - `AuthUser`: identifier(이메일), role 문자열.
  - `IAuthRepository`: `ensureAdminUser`, `findUser`, `createUser` 추상 메서드.
- `AuthService.{h,cpp}`:
  - `authenticate(mode, role, identifier, password, confirmPassword)`: 필수값 검사, 회원가입 시 비번 일치 검사, 저장소가 없으면 실패. `mode=="signup"`이면 `createUser` 호출, 아니면 `findUser`. 성공 시 role/message와 함께 `AuthResult` 반환.
- `SearchService.{h,cpp}`:
  - `recordSearch(email, query)`: 공백 제거 후 `search_history` 테이블 보장 → email로 userId 찾기 → active profile 추정 → insert.
  - `recentSearches(email, limit)`: 사용자 최근 검색어·시간 리스트.
  - `recommendations(email, limit)`: 최근 검색어/시청/마이리스트 제목을 키워드로 LIKE 검색(`fetchTitlesByKeywords`); 없으면 최신 타이틀(`fetchLatestTitles`). duration 문자열에 깨진 `"КІ?"` 포함 버그 존재.
  - 내부 `ensureTable`(DDL), `resolveUserId`, `fetchTitlesByKeywords`(LIKE 검색), `fetchLatestTitles`.
- `RecommendationService.{h,cpp}`:
  - `collectKeywords(email)`: 활성 프로필 기준 `search_history`, `watch_history`, `my_list`에서 키워드를 수집(중복/공백 제거).
  - `recommendations(email, limit)`: 키워드 있으면 LIKE 검색(`fetchTitlesByKeywords`), 없으면 최신작(`fetchLatestTitles`). duration 포맷 동일 버그.
- `PlaybackService.{h,cpp}`:
  - `resolveUserAndProfile(email, userId, profileId, error)`: userId 조회 후 첫 프로필 없으면 생성.
  - `logPlayback(email, title, positionSec, finished)`: `watch_history`에 UPSERT(프로필·타이틀 복합키). 실패 시 메시지 반환.
  - `recentWatchHistory(email, limit)`: 프로필 기준 최근 시청 기록(썸네일/비디오 URL 포함) 반환.
- `SubscriptionService.{h,cpp}`:
  - `listPlans()`: 플랜 테이블이 비어 있으면 Basic/Standard/Premium 기본 플랜을 시드 후 목록 반환.
  - `subscribePlan(email, planId)`: 사용자/플랜 확인 → 이전 구독 비활성화 → 새 구독 삽입(start/end date) → `enforceProfileLimit`로 플랜 허용 개수만큼 오래된 프로필 활성화.
  - `unsubscribePlan(email)`: 활성 구독 비활성화, 모든 프로필 비활성화.
  - `resolveUserId` 헬퍼 포함.

## backend 계층
- `Backend.h/.cpp`:
  - QML 노출용 QObject. 주요 Q_PROPERTY: `heroItem`, `categories`.
  - 필드: `StreamingService`(카탈로그 캐시), `std::unique_ptr<IAuthRepository>`(QtAuthRepository), `AuthService`, `SearchService`, `SubscriptionService`, `PlaybackService`, `RecommendationService`, `QNetworkAccessManager`, `QString m_openaiApiKey`.
  - 헬퍼: `loadApiKey`(`config.json`에서 openaiApiKey 로드), `copyMediaFile`(미디어 파일을 data/images|videos에 타임스탬프 붙여 복사 후 상대경로 반환), `activeProfileIdForUser`(DB에서 활성 프로필 결정·저장), `toVariant` 변환기.
  - 데이터 바인딩: `reload()`→`StreamingService::reload()` 후 `dataChanged` 신호. `heroItem()`, `categories()`.
  - 인증: `authenticate(...)`→`AuthService`. `listUsers()`는 email/role/created_at 나열.
  - 장르/타이틀: `listGenres()`, `addGenre(name)`. `addMovie(...)`는 장르 확인·삽입, `titles`/`title_genres`/`media_files` 삽입, 썸네일/비디오 로컬 복사, 캐시 리로드.
  - 프로필/계정: `userProfile(identifier)`는 users, 활성 프로필 ID, 구독, 프로필 목록, 시청 기록, 마이리스트, 카운트 요약을 반환. `setActiveProfile`, `saveProfile`(프로필 한도 검사·재활성화). 프로필 한도는 `profileLimitForUser`/`enforceProfileLimit`(백엔드 내 별도 구현) 사용.
  - 시청/마이리스트: `addToMyList(...)`(중복 확인 후 삽입), `logPlayback(...)`(단순 insert 기록; PlaybackService와 별개).
  - 구독/결제: `listPlans()`, `subscribePlan(...)`, `unsubscribePlan(...)`(SubscriptionService 일부 로직 중복), `recordPayment(...)`는 데모용 메시지만.
  - 검색/추천: `recordSearch(...)`→SearchService, `listRecommendations(...)`→RecommendationService.
  - GPT 추천: `recommendMovies(userText)`에서 영화 후보를 DB에서 뽑아 OpenAI Chat Completions 호출(`gpt-4o-mini`, Authorization 헤더). JSON 응답 배열(id, reason)을 파싱해 순서를 보존. 실패 시 최신 작품 fallback + 안내 메시지.
  - 에피소드: `listEpisodes(seriesId)`가 시즌/에피소드 목록을 반환.
  - 내부 클래스: `QtSqlDataProvider`(IDataProvider 구현), `QtAuthRepository`(IAuthRepository 구현) 모두 Backend.cpp 안의 익명 네임스페이스에 정의.

## shared 계층
- `DatabaseUtils.h/.cpp`:
  - 경로 계산: `projectRoot`, `databaseFilePath`(FinalProject/data/streaming.db), `imagesDirectory`, `videosDirectory`.
  - 파일 경로 변환: `toAbsoluteMediaPath`(상대→절대), `toFileUrl`(파일 URL).
  - DB 준비: `ensureStorageDirectories`, `ensureDatabase`(마이그레이션 실행), `runMigrations`(추가 컬럼/episodes 테이블 보장), `openDatabase(connectionName)`.
  - 마이그레이션 헬퍼: `ensureColumn`, `hasColumn`으로 스키마 확장.

## models 계층 (QML용 별도 모델)
- `models/MediaModels.h`: Qt 타입(QString/QVector) 버전의 `MediaItem`, `MediaCategory`.
- `StreamingDataModel.{h,cpp}`:
  - 생성자에서 `loadData()` 호출. DB에서 히어로/장르/아이템을 직접 읽어 `MediaItem` 벡터를 채움. featured가 비어 있으면 첫 카테고리 첫 아이템으로 대체.
  - `itemsForGenre`가 장르별 작품 리스트를 조회, `formatDuration`은 `Xm` 또는 `Xh Ym` 포맷 반환.

## main.cpp 상세
- `logMessage` 핸들러: QCoreApplication의 실행 디렉터리에 `debug.log` append, Qt 경고 이상은 stderr에도 출력. 메시지 타입별 프리픽스([DEBUG]/[INFO]/[WARN]/[CRITICAL]/[FATAL]).
- `main`: `QQuickStyle::setStyle("Fusion")`, `Backend` 생성/리로드, QML 컨텍스트에 `backend` 등록, QML 로드 실패 시 -1, 정상 시 `app.exec()`.

## 기타 파일·스크립트
- `data/tmdb_movies.py`, `data/tmdb_series.py`: TMDB API로 DB/이미지/비디오 채우는 유틸, 하드코딩된 API 키 사용(보안 위험).
- `FinalProject.sln`, `.vcxproj` 등: Qt/C++ 빌드 구성. QML은 `qml.qrc` 리소스에 포함.

## QML 주요 페이지와 backend 연계 요약
- `LoginPage.qml`: `backend.authenticate` → 성공 시 Window의 로그인 상태 업데이트.
- `HomePage.qml`/`MoviesPage.qml`/`SeriesPage.qml`: `backend.heroItem`, `backend.categories` 바인딩, 재생 요청은 부모 `handlePlay`.
- `MyListPage.qml`: 필요 시 `backend.addToMyList`; 목록은 `backend.userProfile`의 myList 사용.
- `ProfilePage.qml`: `backend.userProfile`, `saveProfile`, `setActiveProfile`, `listPlans`, `subscribePlan`, `unsubscribePlan`.
- `AdminPage.qml`: `listGenres`, `addGenre`, `addMovie`, `listUsers`; 파일 선택 후 썸네일/비디오 경로를 `addMovie`에 전달.
- `ChatPage.qml`: `backend.recommendMovies`로 GPT 추천 호출, 반환된 reason 포함 리스트 표시, 재생은 `handlePlay`.
- `SearchPage.qml`: `backend.categories` 캐시를 로컬 필터링해 결과 표시(별도 DB 호출 없음).
