import os
import sqlite3
import datetime
from functools import lru_cache
from typing import Dict, Optional, Set, Any, List

import requests

# ============================
# TMDB CONFIG
# ============================

# !!! ЭНД ӨӨРИЙН TMDB V3 API KEY-Г ОРУУЛНА !!!
TMDB_API_KEY = "d00eeedb7006eb69006e6c7246ce46b4"

BASE_URL = "https://api.themoviedb.org/3"
IMAGE_BASE_URL = "https://image.tmdb.org/t/p/w500"

# ============================
# PATHS (data/ 구조 기준)
# ============================

BASE_DIR = os.path.dirname(os.path.abspath(__file__))
DB_PATH = os.path.join(BASE_DIR, "streaming.db")
IMAGES_DIR = os.path.join(BASE_DIR, "images")
VIDEOS_DIR = os.path.join(BASE_DIR, "videos")  # одоогоор ашиглахгүй


# ============================
# HELPER: filesystem & schema
# ============================

def ensure_dirs() -> None:
    os.makedirs(IMAGES_DIR, exist_ok=True)
    os.makedirs(VIDEOS_DIR, exist_ok=True)


def get_connection() -> sqlite3.Connection:
    return sqlite3.connect(DB_PATH)


def get_existing_columns(conn: sqlite3.Connection, table: str) -> Set[str]:
    cur = conn.cursor()
    cur.execute(f"PRAGMA table_info({table})")
    return {row[1] for row in cur.fetchall()}


def ensure_schema(conn: sqlite3.Connection) -> None:
    """
    Одоогийн streaming.db бүтэц дээр:
      - titles хүснэгтэд TMDB талбарууд нэмнэ
      - media_files хүснэгтэд trailer_url нэмнэ
      - episodes хүснэгтийг шинээр үүсгэнэ
    """
    cur = conn.cursor()

    # ----- titles хүснэгт -----
    title_cols = get_existing_columns(conn, "titles")

    new_title_columns = [
        ("tmdb_id", "INTEGER"),
        ("original_title", "TEXT"),
        ("original_lang", "TEXT"),
        ("release_date", "TEXT"),
        ("vote_average", "REAL"),
        ("vote_count", "INTEGER"),
        ("tagline", "TEXT"),
        ("popularity", "REAL"),
    ]

    for col_name, col_type in new_title_columns:
        if col_name not in title_cols:
            cur.execute(f"ALTER TABLE titles ADD COLUMN {col_name} {col_type}")

    # tmdb_id давхардахгүй байхаар UNIQUE index
    cur.execute(
        "CREATE UNIQUE INDEX IF NOT EXISTS idx_titles_tmdb_id ON titles(tmdb_id)"
    )

    # ----- media_files хүснэгт -----
    media_cols = get_existing_columns(conn, "media_files")
    if "trailer_url" not in media_cols:
        cur.execute("ALTER TABLE media_files ADD COLUMN trailer_url TEXT")

    # ----- episodes хүснэгт (TV ангиуд) -----
    cur.execute("""
        CREATE TABLE IF NOT EXISTS episodes (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            series_id INTEGER NOT NULL,        -- titles.id (type='SERIES')
            season_number INTEGER NOT NULL,
            episode_number INTEGER NOT NULL,
            name TEXT,
            overview TEXT,
            air_date TEXT,
            runtime_min INTEGER,
            still_image TEXT,                  -- images/...jpg
            created_at TEXT NOT NULL,
            FOREIGN KEY(series_id) REFERENCES titles(id)
        )
    """)

    cur.execute("""
        CREATE UNIQUE INDEX IF NOT EXISTS idx_episodes_series_season_ep
        ON episodes(series_id, season_number, episode_number)
    """)

    conn.commit()


# ============================
# TMDB API helpers
# ============================

def tmdb_get(path: str, params: Optional[Dict[str, Any]] = None) -> Dict[str, Any]:
    if params is None:
        params = {}
    if not TMDB_API_KEY or TMDB_API_KEY == "YOUR_TMDB_V3_API_KEY_HERE":
        raise RuntimeError("TMDB_API_KEY-г эхлээд өөрийн v3 key-ээр солино уу.")
    params = dict(params)
    params["api_key"] = TMDB_API_KEY
    url = f"{BASE_URL}{path}"
    resp = requests.get(url, params=params, timeout=30)
    resp.raise_for_status()
    return resp.json()


def load_tmdb_tv_genres() -> Dict[int, str]:
    data = tmdb_get("/genre/tv/list", {"language": "ko-KR"})
    genres = data.get("genres", [])
    return {g["id"]: g["name"] for g in genres}


@lru_cache(maxsize=2048)
def fetch_tv_detail(tmdb_id: int, language: str = "ko-KR") -> Dict[str, Any]:
    return tmdb_get(f"/tv/{tmdb_id}", {"language": language})


def fetch_tv_trailer_url(tmdb_id: int) -> Optional[str]:
    """
    TV 시리즈 트레일러 URL (YouTube) 반환.
    1차 시도: ko-KR, 2차: en-US fallback.
    """
    # 1차: 한국어
    data = tmdb_get(f"/tv/{tmdb_id}/videos", {"language": "ko-KR"})
    results = data.get("results", [])
    for v in results:
        site = v.get("site")
        vtype = v.get("type")
        key = v.get("key")
        if site == "YouTube" and vtype in ("Trailer", "Teaser") and key:
            return f"https://www.youtube.com/watch?v={key}"

    # 2차: 영어 fallback
    data = tmdb_get(f"/tv/{tmdb_id}/videos", {"language": "en-US"})
    results = data.get("results", [])
    for v in results:
        site = v.get("site")
        vtype = v.get("type")
        key = v.get("key")
        if site == "YouTube" and vtype in ("Trailer", "Teaser") and key:
            return f"https://www.youtube.com/watch?v={key}"

    return None


def download_poster(poster_path: Optional[str], tmdb_id: int) -> Optional[str]:
    """
    TV series-ийн poster-ийг data/images/ дотор хадгалаад,
    DB-д "images/{tmdb_id}.jpg" гэх мэт харьцангуй замыг буцаана.
    """
    if not poster_path:
        return None

    url = f"{IMAGE_BASE_URL}{poster_path}"
    resp = requests.get(url, stream=True, timeout=30)
    resp.raise_for_status()

    filename = f"{tmdb_id}.jpg"
    rel_path = os.path.join("images", filename)
    full_path = os.path.join(BASE_DIR, rel_path)

    with open(full_path, "wb") as f:
        for chunk in resp.iter_content(8192):
            if chunk:
                f.write(chunk)

    return rel_path


def download_episode_still(still_path: Optional[str], tmdb_id: int,
                           season_number: int, episode_number: int) -> Optional[str]:
    """
    Episode-ийн still image-ийг data/images/ дотор хадгалаад,
    DB-д хадгалах харьцангуй замыг буцаана.
    """
    if not still_path:
        return None

    url = f"{IMAGE_BASE_URL}{still_path}"
    resp = requests.get(url, stream=True, timeout=30)
    resp.raise_for_status()

    filename = f"tv_{tmdb_id}_s{season_number:02d}e{episode_number:02d}.jpg"
    rel_path = os.path.join("images", filename)
    full_path = os.path.join(BASE_DIR, rel_path)

    with open(full_path, "wb") as f:
        for chunk in resp.iter_content(8192):
            if chunk:
                f.write(chunk)

    return rel_path


# ============================
# DB INSERT helpers
# ============================

def get_or_create_genre(conn: sqlite3.Connection, name: str) -> int:
    cur = conn.cursor()
    cur.execute("SELECT id FROM genres WHERE name = ?", (name,))
    row = cur.fetchone()
    if row:
        return row[0]
    cur.execute("INSERT INTO genres(name) VALUES (?)", (name,))
    conn.commit()
    return cur.lastrowid


def save_tv_episodes(
    conn: sqlite3.Connection,
    series_title_id: int,
    tmdb_id: int,
    language: str = "ko-KR",
) -> None:
    """
    TV series-ийн бүх season/episode-ийг TMDB-ээс авч
    episodes хүснэгтэд хадгална.
    """
    cur = conn.cursor()

    detail = fetch_tv_detail(tmdb_id, language=language)
    seasons = detail.get("seasons") or []

    for s in seasons:
        season_number = s.get("season_number")
        if season_number is None or season_number <= 0:
            # season_number 0 нь тусгай (specials) байдаг, хүсвэл алгасаж болно
            continue

        season_data = tmdb_get(
            f"/tv/{tmdb_id}/season/{season_number}",
            {"language": language},
        )
        episodes = season_data.get("episodes") or []

        for ep in episodes:
            ep_num = ep.get("episode_number")
            if ep_num is None:
                continue

            # давхардал шалгах
            cur.execute(
                """
                SELECT id FROM episodes
                WHERE series_id = ? AND season_number = ? AND episode_number = ?
                """,
                (series_title_id, season_number, ep_num),
            )
            if cur.fetchone():
                continue

            name = ep.get("name")
            overview = ep.get("overview")
            air_date = ep.get("air_date")
            runtime = ep.get("runtime")  # байхгүй байж болно
            still_path = ep.get("still_path")
            still_rel = download_episode_still(still_path, tmdb_id, season_number, ep_num) or ""

            cur.execute(
                """
                INSERT INTO episodes (
                    series_id, season_number, episode_number,
                    name, overview, air_date, runtime_min,
                    still_image, created_at
                )
                VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)
                """,
                (
                    series_title_id,
                    season_number,
                    ep_num,
                    name,
                    overview,
                    air_date,
                    runtime,
                    still_rel,
                    datetime.datetime.utcnow().isoformat(),
                ),
            )
        conn.commit()


def save_tv_series(
    conn: sqlite3.Connection,
    tv: Dict[str, Any],
    genre_map: Dict[int, str],
    language: str = "ko-KR",
) -> Optional[int]:
    """
    TMDB 'tv' json нэгийг аваад:
      - titles (type='SERIES')
      - title_genres
      - media_files
      - episodes (анги бүрээр)
    руу хадгална.
    """
    cur = conn.cursor()
    tmdb_id = int(tv["id"])

    # аль хэдийн байгаа эсэх (tmdb_id-гаар)
    cur.execute("SELECT id FROM titles WHERE tmdb_id = ?", (tmdb_id,))
    row = cur.fetchone()
    if row:
        return row[0]

    # Үндсэн талбарууд (list response)
    name = tv.get("name") or tv.get("original_name")
    overview = tv.get("overview")
    popularity = tv.get("popularity")
    vote_average = tv.get("vote_average")
    vote_count = tv.get("vote_count")
    poster_path = tv.get("poster_path")
    first_air_date = tv.get("first_air_date")

    # Detail API-аас нэмэлт талбарууд
    detail = fetch_tv_detail(tmdb_id, language=language)
    original_name = detail.get("original_name")
    original_lang = detail.get("original_language")
    tagline = detail.get("tagline") or None

    if not first_air_date:
        first_air_date = detail.get("first_air_date")

    if first_air_date:
        try:
            release_year = int(first_air_date[:4])
        except ValueError:
            release_year = None
    else:
        release_year = None

    # episode_run_time нь list байж болно, эхний утгыг runtime гэж авна
    episode_run_times = detail.get("episode_run_time") or []
    runtime = episode_run_times[0] if episode_run_times else None

    # titles руу INSERT (type='SERIES')
    cur.execute(
        """
        INSERT INTO titles (
            type, name, description,
            release_year, age_rating, runtime_min,
            accent_color,
            created_at,
            tmdb_id, original_title, original_lang,
            release_date, vote_average, vote_count, tagline, popularity
        )
        VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
        """,
        (
            "SERIES",
            name,
            overview,
            release_year,
            None,   # age_rating - хүсвэл дараа нэмэлт logic
            runtime,
            None,   # accent_color - UI-гаас тогтоож болно
            datetime.datetime.utcnow().isoformat(),
            tmdb_id,
            original_name,
            original_lang,
            first_air_date,     # release_date талбарт first_air_date-г ашиглая
            vote_average,
            vote_count,
            tagline,
            popularity,
        ),
    )
    conn.commit()
    series_title_id = cur.lastrowid

    # genres + title_genres
    genre_ids: List[int] = tv.get("genre_ids") or []
    for gid in genre_ids:
        gname = genre_map.get(gid)
        if not gname:
            continue
        genre_id = get_or_create_genre(conn, gname)
        cur.execute(
            "INSERT OR IGNORE INTO title_genres(title_id, genre_id) VALUES (?, ?)",
            (series_title_id, genre_id),
        )
    conn.commit()

    # poster + trailer
    thumbnail_rel = download_poster(poster_path, tmdb_id) or ""
    trailer_url = fetch_tv_trailer_url(tmdb_id) or ""

    cur.execute(
        """
        INSERT INTO media_files (
            title_id, video_url, thumbnail_url, created_at, trailer_url
        )
        VALUES (?, ?, ?, ?, ?)
        """,
        (
            series_title_id,
            "",  # video_url - одоогоор видео байхгүй
            thumbnail_rel,
            datetime.datetime.utcnow().isoformat(),
            trailer_url,
        ),
    )
    conn.commit()

    # episodes (анги бүрээр хадгалах)
    save_tv_episodes(conn, series_title_id, tmdb_id, language=language)

    return series_title_id


def import_popular_tv_series(
    conn: sqlite3.Connection,
    target_count: int = 50,
    language: str = "ko-KR",
) -> None:
    """
    TMDB 'popular' TV series-үүдийг авч,
    titles(type='SERIES') + media_files + episodes руу хадгална.
    """
    genre_map = load_tmdb_tv_genres()

    imported = 0
    page = 1

    while imported < target_count:
        data = tmdb_get(
            "/tv/popular",
            {"language": language, "page": page},
        )
        results = data.get("results") or []
        if not results:
            print(f"[TV] Цааш үр дүн алга, зогслоо. (page={page})")
            break

        for tv in results:
            series_id = save_tv_series(conn, tv, genre_map, language=language)
            if series_id is not None:
                imported += 1
                print(f"[TV {imported}/{target_count}] series_title_id={series_id} (tmdb_id={tv['id']}) хадгаллаа")
            if imported >= target_count:
                break

        page += 1

    print(f"[TV] ДУУСЛАА: Нийт {imported} TV series-г DB-д хадгаллаа.")


# ============================
# MAIN
# ============================

def main() -> None:
    ensure_dirs()
    conn = get_connection()
    try:
        ensure_schema(conn)
        # 여기서 가져올 시리즈 개수/언어 조정 가능
        import_popular_tv_series(conn, target_count=50, language="ko-KR")
    finally:
        conn.close()


if __name__ == "__main__":
    main()
