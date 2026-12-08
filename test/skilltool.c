/* skilltool: checks SKILL.md structure, hygiene, and byte-exact parity with
   examples/skill/g1.lang..g5.lang (notary-lang S10 U4). Pure C99, TinyCC clean. */
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#define MAX_FILE_BYTES 65536u
#define MAX_LINES 500u
#define MAX_LINE_BYTES 400u
#define EXAMPLE_COUNT 5u
#define SECTION_COUNT 5u

static char g_skill_buf[MAX_FILE_BYTES + 2u];
static char g_example_buf[MAX_FILE_BYTES + 2u];

static int fail(const char *what, const char *name) {
  fprintf(stderr, "FAIL skilltool: %s: %s\n", what, name);
  return 1;
}

static int slurp(const char *path, char *buf, size_t cap, size_t *out_len) {
  FILE *f = fopen(path, "rb");
  size_t n;
  int err;
  if (f == NULL) {
    return fail("cannot open", path);
  }
  n = fread(buf, 1u, cap + 1u, f);
  err = ferror(f);
  if (fclose(f) != 0 || err) {
    return fail("read error", path);
  }
  if (n == 0u) {
    return fail("empty file", path);
  }
  if (n > cap) {
    return fail("file exceeds 64 KiB", path);
  }
  if (memchr(buf, 0, n) != NULL) {
    return fail("NUL byte in file", path);
  }
  buf[n] = '\0';
  *out_len = n;
  return 0;
}

static int check_lines(const char *buf, size_t len, const char *path) {
  size_t i;
  size_t lines = 0u;
  size_t line_len = 0u;
  for (i = 0u; i < len; i++) {
    if (buf[i] == '\n') {
      if (line_len > MAX_LINE_BYTES) {
        return fail("line exceeds 400 bytes", path);
      }
      lines++;
      line_len = 0u;
    } else {
      line_len++;
      if (line_len > MAX_LINE_BYTES) {
        return fail("line exceeds 400 bytes", path);
      }
    }
  }
  if (line_len > 0u) {
    lines++;
  }
  if (lines > MAX_LINES) {
    return fail("file exceeds 500 lines", path);
  }
  return 0;
}

static int check_dashes(const char *buf, size_t len, const char *path) {
  size_t i;
  for (i = 0u; i + 2u < len; i++) {
    unsigned char b0 = (unsigned char)buf[i];
    unsigned char b1 = (unsigned char)buf[i + 1u];
    unsigned char b2 = (unsigned char)buf[i + 2u];
    if (b0 == 0xE2u && b1 == 0x80u && (b2 == 0x93u || b2 == 0x94u)) {
      return fail("forbidden dash", path);
    }
  }
  return 0;
}

static int is_name_char(char c) {
  return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
}

static int check_front_matter(const char *buf, size_t len, const char *path,
                              const char **out_body) {
  const char *fm_end;
  const char *p;
  const char *limit;
  unsigned name_seen = 0u;
  unsigned desc_seen = 0u;

  if (len < 4u || memcmp(buf, "---\n", 4u) != 0) {
    return fail("missing front matter open", path);
  }
  fm_end = strstr(buf + 3u, "\n---\n");
  if (fm_end == NULL) {
    return fail("missing front matter close", path);
  }

  p = buf + 4u;
  limit = fm_end + 1u;
  while (p < limit) {
    const char *nl = (const char *)memchr(p, '\n', (size_t)(limit - p));
    size_t l = (nl != NULL) ? (size_t)(nl - p) : (size_t)(limit - p);
    if (l >= 6u && memcmp(p, "name: ", 6u) == 0) {
      const char *val = p + 6u;
      size_t vlen = l - 6u;
      size_t k;
      if (vlen < 1u || vlen > 64u) {
        return fail("bad front matter name length", path);
      }
      for (k = 0u; k < vlen; k++) {
        if (!is_name_char(val[k])) {
          return fail("bad front matter name char", path);
        }
      }
      if (vlen != 11u || memcmp(val, "notary-lang", 11u) != 0) {
        return fail("unexpected front matter name", path);
      }
      name_seen++;
    } else if (l >= 13u && memcmp(p, "description: ", 13u) == 0) {
      size_t vlen = l - 13u;
      if (vlen < 1u || vlen > 1024u) {
        return fail("bad front matter description length", path);
      }
      desc_seen++;
    }
    if (nl == NULL) {
      break;
    }
    p = nl + 1u;
  }

  if (name_seen != 1u) {
    return fail("missing or duplicate front matter name", path);
  }
  if (desc_seen != 1u) {
    return fail("missing or duplicate front matter description", path);
  }

  *out_body = fm_end + 4u;
  return 0;
}

static size_t count_sub(const char *hay, const char *needle) {
  size_t count = 0u;
  size_t nlen = strlen(needle);
  const char *p = hay;
  if (nlen == 0u) {
    return 0u;
  }
  while ((p = strstr(p, needle)) != NULL) {
    count++;
    p += nlen;
  }
  return count;
}

static const char *find_fence_end(const char *block) {
  const char *p = block;
  while (*p != '\0') {
    const char *nl = strchr(p, '\n');
    size_t l = (nl != NULL) ? (size_t)(nl - p) : strlen(p);
    if (l == 3u && memcmp(p, "```", 3u) == 0) {
      return p;
    }
    if (nl == NULL) {
      return NULL;
    }
    p = nl + 1u;
  }
  return NULL;
}

int main(int argc, char **argv) {
  static const char *const sections[SECTION_COUNT] = {
      "## When to use",
      "## The loop",
      "## Commands",
      "## Diagnostics",
      "## Examples",
  };
  const char *skill_path;
  const char *ex_dir;
  const char *body = NULL;
  size_t skill_len = 0u;
  unsigned i;

  if (argc != 3) {
    fprintf(stderr, "usage: skilltool SKILL_MD EXAMPLES_DIR\n");
    return 2;
  }
  skill_path = argv[1];
  ex_dir = argv[2];

  if (slurp(skill_path, g_skill_buf, MAX_FILE_BYTES, &skill_len) != 0) {
    return 1;
  }
  if (check_lines(g_skill_buf, skill_len, skill_path) != 0) {
    return 1;
  }
  if (check_dashes(g_skill_buf, skill_len, skill_path) != 0) {
    return 1;
  }
  if (check_front_matter(g_skill_buf, skill_len, skill_path, &body) != 0) {
    return 1;
  }

  for (i = 0u; i < SECTION_COUNT; i++) {
    char sec_pat[64];
    int sn = snprintf(sec_pat, sizeof sec_pat, "\n%s\n", sections[i]);
    if (sn < 0 || (size_t)sn >= sizeof sec_pat ||
        count_sub(body, sec_pat) != 1u) {
      return fail("section count not 1", sections[i]);
    }
  }
  if (count_sub(body, "\n## ") != SECTION_COUNT) {
    return fail("unexpected ## section", skill_path);
  }
  if (count_sub(body, "\n```notary\n") != EXAMPLE_COUNT) {
    return fail("notary fence count not 5", skill_path);
  }
  if (count_sub(body, "\nFile: `") != EXAMPLE_COUNT) {
    return fail("File marker count not 5", skill_path);
  }

  for (i = 1u; i <= EXAMPLE_COUNT; i++) {
    char marker[384];
    char fpath[320];
    int mn;
    int fn;
    const char *p;
    const char *block;
    const char *end;
    size_t block_len;
    size_t file_len = 0u;

    mn = snprintf(marker, sizeof marker, "\nFile: `%s/g%u.lang`\n\n```notary\n",
                  ex_dir, i);
    if (mn < 0 || (size_t)mn >= sizeof marker) {
      return fail("marker path too long", ex_dir);
    }
    fn = snprintf(fpath, sizeof fpath, "%s/g%u.lang", ex_dir, i);
    if (fn < 0 || (size_t)fn >= sizeof fpath) {
      return fail("example path too long", ex_dir);
    }
    if (count_sub(body, marker) != 1u) {
      return fail("example marker count not 1", fpath);
    }
    p = strstr(body, marker);
    if (p == NULL) {
      return fail("example marker missing", fpath);
    }
    block = p + (size_t)mn;
    end = find_fence_end(block);
    if (end == NULL) {
      return fail("unclosed code block", fpath);
    }
    block_len = (size_t)(end - block);
    if (slurp(fpath, g_example_buf, MAX_FILE_BYTES, &file_len) != 0) {
      return 1;
    }
    if (block_len != file_len || memcmp(block, g_example_buf, file_len) != 0) {
      return fail("block mismatch", fpath);
    }
  }

  printf("skilltool: 5 program blocks equal their files\n");
  return 0;
}
