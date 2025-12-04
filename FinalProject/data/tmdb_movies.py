import os
import sqlite3
import datetime
from functools import lru_cache
from typing import Dict, Optional, Set, Any, List

import requests

# ============================
# TMDB CONFIG
# ============================

# !!! ЭНД ӨӨРИЙН KEY-Г ОРУУЛ !!!
TMDB_API_KEY = "d00eeedb7006eb69006e6c7246ce46b4"

BASE_URL = "https://api.themoviedb.org/3"
IMAGE_BASE_URL = "https://image.tmdb.org/t/p/w500"

# ============================
# PATHS (based on data/ 구조)
# ============================

BASE_DIR = os.path.dirname(os.path.abspath(__file__))
DB_PATH = os.path.join(BASE_DIR, "streaming.db")
IMAGES_DIR = os.path.join(BASE_DIR, "images")
VIDEOS_DIR = os.path.join(BASE_DIR, "videos")  # одоохондоо ашиглахгүй ч үүсгээд тавина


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
    Одоогийн streaming.db бүтэц дээр нэмэлт TMDB талбаруудыг
    quietly нэмнэ. (байгаа бол алгасна)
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

    conn.commit()


# ============================
# TMDB API helpers
# ============================

def tmdb_get(path: str, params: Optional[Dict[str, Any]] = None) -> Dict[str, Any]:
    if params is None:
        params = {}
    if not TMDB_API_KEY or TMDB_API_KEY == "3b5663b6c0dc5b3b530915aaac71ef91":
        raise RuntimeError("TMDB_API_KEY-г эхлээд өөрийн key-ээр солино уу.")
    params = dict(params)
    params["api_key"] = TMDB_API_KEY
    url = f"{BASE_URL}{path}"
    resp = requests.get(url, params=params, timeout=30)
    resp.raise_for_status()
    return resp.json()


def load_tmdb_genres() -> Dict[int, str]:
    data = tmdb_get("/genre/movie/list", {"language": "ko-KR"})
    genres = data.get("genres", [])
    return {g["id"]: g["name"] for g in genres}


@lru_cache(maxsize=2048)
def fetch_movie_detail(tmdb_id: int) -> Dict[str, Any]:
    return tmdb_get(f"/movie/{tmdb_id}", {"language": "ko-KR"})


def fetch_trailer_url(tmdb_id: int) -> Optional[str]:
    data = tmdb_get(f"/movie/{tmdb_id}/videos", {"language": "ko-KR"})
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
    TMDB poster-ийг data/images/ дотор хадгалаад,
    DB-д "images/12345.jpg" гэх мэт харьцангуй замыг буцаана.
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


def save_movie(
    conn: sqlite3.Connection,
    movie: Dict[str, Any],
    genre_map: Dict[int, str],
) -> Optional[int]:
    """
    TMDB 'movie' json нэгийг аваад:
      - titles
      - title_genres
      - media_files
    хүснэгтүүдэд оруулна.
    Хэрвээ tmdb_id аль хэдийн байвал алгасна.
    """
    cur = conn.cursor()
    tmdb_id = int(movie["id"])

    # аль хэдийн байгаа эсэх
    cur.execute("SELECT id FROM titles WHERE tmdb_id = ?", (tmdb_id,))
    row = cur.fetchone()
    if row:
        return row[0]

    # Үндсэн талбарууд
    title = movie.get("title") or movie.get("name")
    overview = movie.get("overview")
    vote_average = movie.get("vote_average")
    vote_count = movie.get("vote_count")
    popularity = movie.get("popularity")
    original_title = movie.get("original_title")
    original_lang = movie.get("original_language")
    poster_path = movie.get("poster_path")

    # Дэлгэрэнгүй мэдээлэл : runtime, tagline, release_date
    detail = fetch_movie_detail(tmdb_id)
    runtime = detail.get("runtime")
    tagline = detail.get("tagline") or None
    release_date = detail.get("release_date") or movie.get("release_date")
    if release_date:
        try:
            release_year = int(release_date[:4])
        except ValueError:
            release_year = None
    else:
        release_year = None

    # titles хүснэгт рүү INSERT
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
            "MOVIE",
            title,
            overview,
            release_year,
            None,           # age_rating - хүсвэл дараа plugin хийж болно
            runtime,
            None,           # accent_color - UI талд ашиглах бол хожим
            datetime.datetime.utcnow().isoformat(),
            tmdb_id,
            original_title,
            original_lang,
            release_date,
            vote_average,
            vote_count,
            tagline,
            popularity,
        ),
    )
    conn.commit()
    title_id = cur.lastrowid

    # genres + title_genres
    genre_ids: List[int] = movie.get("genre_ids") or []
    for gid in genre_ids:
        gname = genre_map.get(gid)
        if not gname:
            continue
        genre_id = get_or_create_genre(conn, gname)
        cur.execute(
            "INSERT OR IGNORE INTO title_genres(title_id, genre_id) VALUES (?, ?)",
            (title_id, genre_id),
        )
    conn.commit()

    # Poster татах + Trailer URL авах
    thumbnail_rel = download_poster(poster_path, tmdb_id) or ""
    trailer_url = fetch_trailer_url(tmdb_id) or ""

    # media_files рүү INSERT
    # video_url, thumbnail_url, created_at NOT NULL тул хоосон string ч байлаа гэсэн заавал утга өгөх ёстой
    cur.execute(
        """
        INSERT INTO media_files (
            title_id, video_url, thumbnail_url, created_at, trailer_url
        )
        VALUES (?, ?, ?, ?, ?)
        """,
        (
            title_id,
            "",  # Одоогоор жинхэнэ видео байхгүй тул хоосон string
            thumbnail_rel,
            datetime.datetime.utcnow().isoformat(),
            trailer_url,
        ),
    )
    conn.commit()

    return title_id


def import_popular_movies(
    conn: sqlite3.Connection,
    target_count: int = 1000,
    language: str = "ko-KR",
) -> None:
    """
    TMDB 'popular' кинонуудыг олон page-ээр авч,
    target_count хүрэх хүртэл DB-д хадгална.
    """
    genre_map = load_tmdb_genres()

    imported = 0
    page = 1

    while imported < target_count:
        data = tmdb_get(
            "/movie/popular",
            {"language": language, "page": page},
        )
        results = data.get("results") or []
        if not results:
            print(f"Цааш үр дүн алга, зогслоо. (page={page})")
            break

        for movie in results:
            title_id = save_movie(conn, movie, genre_map)
            if title_id is not None:
                imported += 1
                print(f"[{imported}/{target_count}] title_id={title_id} (tmdb_id={movie['id']}) хадгаллаа")
            if imported >= target_count:
                break

        page += 1

    print(f"ДУУСЛАА: Нийт {imported} киног DB-д хадгаллаа.")


# ============================
# MAIN
# ============================

def main() -> None:
    ensure_dirs()
    conn = get_connection()
    try:
        ensure_schema(conn)
        # Хүсвэл эндээс target_count-ыг өөрчилж болно
        import_popular_movies(conn, target_count=1000, language="ko-KR")
    finally:
        conn.close()


if __name__ == "__main__":
    main()
