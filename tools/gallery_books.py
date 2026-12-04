"""Build small, cover-first sample EPUBs from real Standard Ebooks editions.

This runs only for emulator/gallery fixtures, never the Kindle installer.
Only a verified jacket and an escaped excerpt of a real chapter are included.
"""
import concurrent.futures
import hashlib
import html
import json
import os
import re
import tempfile
import urllib.parse
import urllib.request
import xml.etree.ElementTree as ET
import zipfile
from pathlib import Path

MANIFEST = Path(__file__).with_name("config") / "gallery-books.json"
COVER_HOST = "standardebooks.org"
SOURCE_HOST = "raw.githubusercontent.com"
USER_AGENT = "LUMEN documentation gallery (https://github.com/MerlinHof/Lumen)"
XHTML = "{http://www.w3.org/1999/xhtml}"


class _SameOriginRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        parsed = urllib.parse.urlsplit(newurl)
        if parsed.scheme != "https" or parsed.netloc != urllib.parse.urlsplit(req.full_url).netloc:
            raise OSError("unexpected origin while fetching a gallery edition")
        return super().redirect_request(req, fp, code, msg, headers, newurl)


def _source(url, digest, maximum, cache):
    if not re.fullmatch(r"[a-f0-9]{64}", digest):
        raise ValueError("invalid gallery source digest")
    local = cache / digest
    if local.is_file():
        with local.open("rb") as stream:
            data = stream.read(maximum + 1)
        if data and len(data) <= maximum and hashlib.sha256(data).hexdigest() == digest:
            return data
    opener = urllib.request.build_opener(_SameOriginRedirect())
    request = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
    with opener.open(request, timeout=9) as stream:
        data = stream.read(maximum + 1)
    if not data or len(data) > maximum or hashlib.sha256(data).hexdigest() != digest:
        raise ValueError(f"source size or SHA-256 did not match: {url}")
    with tempfile.NamedTemporaryFile(dir=cache, delete=False) as fresh:
        tmp = Path(fresh.name)
        fresh.write(data)
    try:
        tmp.replace(local)
    finally:
        tmp.unlink(missing_ok=True)
    return data


def _write_sample(index, book, target, cache):
    parsed = urllib.parse.urlsplit(book["edition"])
    if (
        parsed.scheme != "https" or parsed.netloc != COVER_HOST
        or parsed.query or parsed.fragment
        or not re.fullmatch(r"/ebooks/[a-z0-9-]+/[a-z0-9-]+", parsed.path)
        or not re.fullmatch(r"[a-f0-9]{40}", book["source_commit"])
        or not re.fullmatch(r"text/[a-z0-9-]+\.xhtml", book["chapter"])
    ):
        raise ValueError("unexpected gallery edition path")
    group = parsed.path.removeprefix("/ebooks/").replace("/", "_")
    cover_url = f"{book['edition']}/downloads/cover.jpg"
    chapter_url = (
        f"https://{SOURCE_HOST}/standardebooks/{group}/{book['source_commit']}/"
        f"src/epub/{book['chapter']}"
    )
    cover = _source(cover_url, book["cover_sha256"], 2 * 1024 * 1024, cache)
    chapter = _source(chapter_url, book["chapter_sha256"], 512 * 1024, cache)
    if not cover.startswith(b"\xff\xd8") or b"<!DOCTYPE" in chapter.upper():
        raise ValueError(f"invalid jacket or chapter for {book['title']}")
    document = ET.fromstring(chapter)
    body = document.find(f"{XHTML}body")
    if body is None:
        raise ValueError(f"chapter has no body: {book['title']}")
    paragraphs = [
        " ".join("".join(p.itertext()).split())
        for p in list(body.iter(f"{XHTML}p"))[:100]
    ]
    text = "".join(f"<p>{html.escape(p)}</p>" for p in paragraphs if p)
    if not text:
        raise ValueError(f"chapter has no excerpt: {book['title']}")
    title = html.escape(book["title"])
    author = html.escape(book["author"])
    edition = html.escape(book["edition"])
    header = '<html xmlns="http://www.w3.org/1999/xhtml"><head>'
    with zipfile.ZipFile(target / f"{index:02d}-{group}.epub", "w", zipfile.ZIP_DEFLATED) as archive:
        archive.writestr("mimetype", "application/epub+zip", compress_type=zipfile.ZIP_STORED)
        archive.writestr(
            "META-INF/container.xml",
            '<container xmlns="urn:oasis:names:tc:opendocument:xmlns:container" version="1.0">'
            '<rootfiles><rootfile full-path="book.opf" media-type="application/oebps-package+xml"/>'
            "</rootfiles></container>",
        )
        archive.writestr(
            "book.opf",
            '<package xmlns="http://www.idpf.org/2007/opf" version="2.0" unique-identifier="id">'
            '<metadata xmlns:dc="http://purl.org/dc/elements/1.1/">'
            f'<dc:identifier id="id">lumen-gallery-{group}</dc:identifier>'
            f"<dc:title>{title}</dc:title><dc:creator>{author}</dc:creator>"
            f"<dc:language>en</dc:language><dc:source>{edition}</dc:source>"
            '<meta name="cover" content="cover"/></metadata><manifest>'
            '<item id="cover" href="cover.jpg" media-type="image/jpeg"/>'
            '<item id="coverpage" href="cover.xhtml" media-type="application/xhtml+xml"/>'
            '<item id="text" href="text.xhtml" media-type="application/xhtml+xml"/>'
            '</manifest><spine><itemref idref="coverpage"/><itemref idref="text"/></spine></package>',
        )
        archive.writestr("cover.jpg", cover)
        archive.writestr(
            "cover.xhtml",
            f"{header}<title>{title}</title><style>body{{margin:0;padding:0}}"
            'img{width:100%;height:auto}</style></head>'
            f'<body><img src="cover.jpg" alt="{title}"/></body></html>',
        )
        archive.writestr(
            "text.xhtml",
            f"{header}<title>{title}</title></head><body><h1>{title}</h1>{text}</body></html>",
        )


def seed_gallery_books(destination, cache):
    """Add verified sample editions without replacing existing books, or raise.

    Cache only immutable verified source bytes; first seed requires Internet.
    This function never sees a user's book directory.
    """
    destination, cache = Path(destination), Path(cache)
    destination.mkdir(parents=True, exist_ok=True)
    cache.mkdir(parents=True, exist_ok=True)
    books = json.loads(MANIFEST.read_text(encoding="utf-8"))["books"]
    added = 0
    with tempfile.TemporaryDirectory(prefix=".lumen-editions-", dir=destination) as tmp:
        target = Path(tmp)
        with concurrent.futures.ThreadPoolExecutor(max_workers=6) as pool:
            list(pool.map(lambda row: _write_sample(*row, target, cache), enumerate(books)))
        for sample in sorted(target.iterdir()):
            try:
                # The temp directory is on the same filesystem. Link without
                # overwriting even if someone adds a book while seeding.
                os.link(sample, destination / sample.name)
            except FileExistsError:
                continue
            added += 1
    return added
