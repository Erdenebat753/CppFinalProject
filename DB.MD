# DB 구조 개요 (SQLite)
프로젝트는 단일 파일 `FinalProject/data/streaming.db`를 사용합니다. 아래 스키마는 코드·스크립트에서 사용되는 테이블과 컬럼을 정리한 것입니다. (일부는 코드에서 추론한 컬럼으로, 실제 DB와 다를 수 있음)

## 핵심 콘텐츠 테이블
- `titles`
  - `id` INTEGER PK AUTOINCREMENT
  - `type` TEXT (`movie`/`series` 등)
  - `name` TEXT, `description` TEXT
  - `age_rating` TEXT, `runtime_min` INTEGER, `accent_color` TEXT
  - TMDB 컬럼(마이그레이션/스크립트에서 추가): `tmdb_id` INTEGER UNIQUE, `original_title` TEXT, `original_lang` TEXT, `release_date` TEXT, `vote_average` REAL, `vote_count` INTEGER, `tagline` TEXT, `popularity` REAL
  - `created_at` TEXT (삽입 시점, 스크립트에 따라 존재)
- `genres`
  - `id` INTEGER PK AUTOINCREMENT
  - `name` TEXT UNIQUE
- `title_genres`
  - `title_id` INTEGER FK → titles.id
  - `genre_id` INTEGER FK → genres.id
  - (복합 UNIQUE 제약은 코드에 명시되지 않았으나 중복을 허용하지 않는 것이 기대됨)
- `media_files`
  - `id` INTEGER PK AUTOINCREMENT
  - `title_id` INTEGER FK → titles.id
  - `thumbnail_url` TEXT (상대 경로), `video_url` TEXT (상대 경로)
  - 트레일러 관련: `trailer_key` TEXT, `trailer_site` TEXT, `trailer_url` TEXT

## 사용자·프로필·구독
- `users`
  - `id` INTEGER PK AUTOINCREMENT
  - `email` TEXT UNIQUE, `password` TEXT (평문 저장), `role` TEXT(`admin`/`user`)
  - `created_at` TEXT, `active_profile_id` INTEGER (선택된 프로필)
- `profiles`
  - `id` INTEGER PK AUTOINCREMENT
  - `user_id` INTEGER FK → users.id
  - `name` TEXT, `avatar_url` TEXT, `is_kid` INTEGER(0/1), `is_active` INTEGER(0/1, 플랜 한도 적용)
  - `created_at` TEXT
- `subscription_plans`
  - `id` INTEGER PK AUTOINCREMENT
  - `name` TEXT, `price_month` REAL, `duration_days` INTEGER, `max_profiles` INTEGER, `max_quality` TEXT
- `user_subscriptions`
  - `id` INTEGER PK AUTOINCREMENT
  - `user_id` INTEGER FK → users.id
  - `plan_id` INTEGER FK → subscription_plans.id
  - `start_date` TEXT, `end_date` TEXT, `is_active` INTEGER(0/1)
  - `created_at` TEXT (있을 수 있음)

## 시청/목록/검색 기록
- `my_list`
  - `id` INTEGER PK AUTOINCREMENT
  - `profile_id` INTEGER FK → profiles.id
  - `title_id` INTEGER FK → titles.id
  - `added_at` TEXT
- `watch_history`
  - `id` INTEGER PK AUTOINCREMENT (또는 profile_id+title_id UNIQUE, 코드에서는 UPSERT 사용)
  - `profile_id` INTEGER FK → profiles.id
  - `title_id` INTEGER FK → titles.id
  - `position_sec` INTEGER, `is_finished` INTEGER(0/1), `updated_at` TEXT
- `search_history`
  - `id` INTEGER PK AUTOINCREMENT
  - `user_id` INTEGER FK → users.id
  - `profile_id` INTEGER FK → profiles.id (nullable)
  - `query` TEXT, `created_at` TEXT DEFAULT datetime('now')

## 에피소드 (시리즈)
- `episodes`
  - `id` INTEGER PK AUTOINCREMENT
  - `series_id` INTEGER FK → titles.id (type='series')
  - `season_number` INTEGER, `episode_number` INTEGER
  - `name` TEXT, `overview` TEXT, `air_date` TEXT, `runtime_min` INTEGER, `still_image` TEXT
  - `created_at` TEXT DEFAULT datetime('now')
  - 인덱스(스크립트): `idx_episodes_series_season_ep` on (series_id, season_number, episode_number)

## 인덱스·제약 요약
- `titles.tmdb_id` UNIQUE (TMDB import 스크립트에서 생성).
- `episodes` 복합 UNIQUE 인덱스 (series_id, season_number, episode_number) 스크립트에서 생성.
- 기타 FK 제약은 SQLite 특성상 pragma 설정에 따라 강제되지 않을 수 있으나, 코드와 스크립트는 FK를 전제로 동작.

## 주로 사용되는 쿼리·관계 (코드 기반)
- 장르별 조회: `titles` ↔ `title_genres` ↔ `genres`, `media_files` LEFT JOIN.
- 사용자 인증: `users`에서 email/password 일치, role 반환. 기본 admin 계정이 생성됨.
- 프로필 활성화: `users.active_profile_id` + `profiles.is_active`를 조합해 활성 프로필 결정.
- 구독 한도: `user_subscriptions`의 활성 구독과 `subscription_plans.max_profiles`를 사용해 활성 프로필 수를 제한.
- 시청 기록: `watch_history`에 UPSERT(프로필·타이틀 단위), 최신순 조회.
- 마이리스트: `my_list`에 삽입 후 최신순 조회.
- 검색 기록: `search_history`에 삽입, 최근 검색·시청·마이리스트 키워드를 기반으로 추천.
- 추천/GPT: `titles` + `media_files`에서 영화 후보를 뽑아 OpenAI API에 전달 후 이유와 함께 반환.


