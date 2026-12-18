#!/usr/bin/env bash
#
# upstream-apply-check.sh — dry-run the Haiku port's patch stack against an
# upstream Ladybird checkout and report, per patch and per file, what still
# applies.
#
# This is the single source of truth for the "keep current" check (issue #50).
# The workflow .github/workflows/upstream-apply-check.yml calls it; it is also
# runnable by hand:
#
#     PORT_DIR=. UPSTREAM_DIR=/path/to/ladybird-at-tag \
#       .github/scripts/upstream-apply-check.sh
#
# Inputs (environment):
#   PORT_DIR       port checkout holding the patch stack (default: .)
#   UPSTREAM_DIR   upstream Ladybird worktree, already at the target tag
#                  (required). Applied patches mutate this tree, so it must be
#                  a throwaway checkout.
#   UPSTREAM_TAG   label for the report (default: whatever HEAD is in UPSTREAM_DIR)
#   SUMMARY_FILE   markdown report destination (default: stdout; CI passes
#                  $GITHUB_STEP_SUMMARY)
#
# Patch order is read from recipe/scripts/run-wall-build.sh (core owns that
# file and is actively re-ordering the stack). If that extraction yields
# nothing, the hard-coded FALLBACK_ORDER below is used. Missing patch files are
# skipped, not failed.
#
# The patches are applied cumulatively, in order, into UPSTREAM_DIR: a patch
# that applies is committed to the working tree so the next patch is checked
# against the state it really expects. A patch that fails leaves the tree
# untouched and the run is marked failed.
#
# Exit status: 0 if every present patch applied cleanly; 1 if any failed.
# A hard error (bad arguments, missing tools) exits 2.

set -u

PORT_DIR="${PORT_DIR:-.}"
UPSTREAM_DIR="${UPSTREAM_DIR:-}"
SUMMARY_FILE="${SUMMARY_FILE:-/dev/stdout}"

# Fallback order if run-wall-build.sh cannot be parsed. Paths are tried at the
# repo root and under recipe/patches/. This is core's proposed per-area split
# (see docs/upstream-tracking.md); files that do not exist yet are skipped.
FALLBACK_ORDER="
recipe/patches/ladybird-haiku.patch
ladybird-services-haiku.patch
ladybird-wasm-haiku.patch
ladybird-audio-haiku.patch
ladybird-haiku-ui.patch
"

die() { echo "upstream-apply-check: $*" >&2; exit 2; }

[ -n "$UPSTREAM_DIR" ] || die "UPSTREAM_DIR is required"
[ -d "$UPSTREAM_DIR/.git" ] || [ -f "$UPSTREAM_DIR/.git" ] || die "UPSTREAM_DIR ($UPSTREAM_DIR) is not a git checkout"
command -v git >/dev/null 2>&1 || die "git not found"

PORT_DIR="$(cd "$PORT_DIR" && pwd)" || die "PORT_DIR not found"
UPSTREAM_DIR="$(cd "$UPSTREAM_DIR" && pwd)" || die "UPSTREAM_DIR not found"
UPSTREAM_TAG="${UPSTREAM_TAG:-$(git -C "$UPSTREAM_DIR" describe --tags --always 2>/dev/null || git -C "$UPSTREAM_DIR" rev-parse --short HEAD)}"
UPSTREAM_SHA="$(git -C "$UPSTREAM_DIR" rev-parse HEAD 2>/dev/null || echo unknown)"

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

# ---- resolve the patch order --------------------------------------------------

# Resolve the shell variables run-wall-build.sh uses for patch paths into
# repo-relative paths. $REPO is the port root, $RECIPE is $REPO/recipe; any
# other *PATCH* variable is read from its top-level assignment in the script.
resolve_token() {
	# $1 = raw token (may contain $REPO, $RECIPE, ${UI_PATCH}, quotes)
	local tok="$1" script="$2"
	tok="${tok%\"}"; tok="${tok#\"}"
	tok="${tok%\'}"; tok="${tok#\'}"
	# Expand named *_PATCH variables first (they themselves contain $REPO).
	# Bash parameter-expansion replacement is used (not sed): it is literal and
	# identical on bash 3.2 (macOS) and 5 (CI), where BSD sed's lack of \b bit.
	local guard=0
	while printf '%s' "$tok" | grep -q '\$'; do
		guard=$((guard + 1)); [ "$guard" -gt 6 ] && break
		local var
		var="$(printf '%s' "$tok" | sed -n 's/.*\${\{0,1\}\([A-Za-z_][A-Za-z0-9_]*\)}\{0,1\}.*/\1/p' | head -1)"
		[ -n "$var" ] || break
		local val=""
		case "$var" in
			REPO)   val="$PORT_DIR" ;;
			RECIPE) val="$PORT_DIR/recipe" ;;
			*)
				val="$(grep -E "^[[:space:]]*${var}=" "$script" | head -1 | sed -E "s/^[[:space:]]*${var}=//; s/^[\"']//; s/[\"'].*$//")"
				;;
		esac
		[ -n "$val" ] || break
		# Substitute both ${VAR} and $VAR spellings.
		tok="${tok//\$\{$var\}/$val}"
		tok="${tok//\$$var/$val}"
	done
	printf '%s\n' "$tok"
}

extract_order() {
	local script="$PORT_DIR/recipe/scripts/run-wall-build.sh"
	[ -f "$script" ] || return 1
	# Body of phase_lbpatch(): from its definition to the first line that is a
	# lone closing brace.
	local body
	body="$(awk '/^phase_lbpatch\(\)[[:space:]]*\{/{f=1} f{print} f&&/^\}/{exit}' "$script")"
	[ -n "$body" ] || return 1
	local found=0
	# Forward applies only: skip "git apply -R" (reverse) lines.
	printf '%s\n' "$body" | while IFS= read -r line; do
		case "$line" in
			*"git apply -R"*) continue ;;
		esac
		local tok=""
		case "$line" in
			*"patch "*"<"*)
				tok="$(printf '%s' "$line" | sed -n 's/.*<[[:space:]]*\([^[:space:]].*\)$/\1/p')" ;;
			*"git apply"*)
				tok="$(printf '%s' "$line" | sed -n 's/.*git apply[^"'"'"']*\(["'"'"'][^"'"'"']*["'"'"']\).*/\1/p')" ;;
		esac
		[ -n "$tok" ] || continue
		local path
		path="$(resolve_token "$tok" "$script")"
		case "$path" in *.patch) ;; *) continue ;; esac
		# Emit repo-relative where possible.
		case "$path" in
			"$PORT_DIR"/*) path="${path#"$PORT_DIR"/}" ;;
		esac
		printf '%s\n' "$path"
		found=1
	done
	return 0
}

ORDER="$(extract_order)"
ORDER_SOURCE="run-wall-build.sh"
if [ -z "$(printf '%s' "$ORDER" | tr -d '[:space:]')" ]; then
	ORDER="$FALLBACK_ORDER"
	ORDER_SOURCE="fallback list (run-wall-build.sh not parseable)"
fi

# ---- helpers ------------------------------------------------------------------

# Locate a patch file: accept a repo-relative path, or a bare name tried at the
# repo root and under recipe/patches/.
locate_patch() {
	local name="$1"
	if [ -f "$PORT_DIR/$name" ]; then printf '%s\n' "$PORT_DIR/$name"; return 0; fi
	local base; base="$(basename "$name")"
	if [ -f "$PORT_DIR/$base" ]; then printf '%s\n' "$PORT_DIR/$base"; return 0; fi
	if [ -f "$PORT_DIR/recipe/patches/$base" ]; then printf '%s\n' "$PORT_DIR/recipe/patches/$base"; return 0; fi
	return 1
}

# Split a git-format patch into one sub-patch per file under $WORK/parts,
# echoing "<partfile>\t<path>" lines in order.
split_patch() {
	local patch="$1" outdir="$WORK/parts"
	rm -rf "$outdir"; mkdir -p "$outdir"
	awk -v outdir="$outdir" '
		/^diff --git / {
			n++
			part = sprintf("%s/part.%04d.patch", outdir, n)
			path = $0
			sub(/^diff --git a\/.* b\//, "", path)
			paths[n] = path
		}
		n > 0 { print > (sprintf("%s/part.%04d.patch", outdir, n)) }
		END {
			for (i = 1; i <= n; i++)
				printf "%s/part.%04d.patch\t%s\n", outdir, i, paths[i]
		}
	' "$patch"
}

# ---- run ----------------------------------------------------------------------

# Markdown accumulates in $WORK/summary.md, then is copied to SUMMARY_FILE.
SUM="$WORK/summary.md"
: > "$SUM"

{
	echo "## Upstream apply-check — \`$UPSTREAM_TAG\`"
	echo
	echo "- Upstream commit: \`$UPSTREAM_SHA\`"
	echo "- Port ref: \`$(git -C "$PORT_DIR" rev-parse --abbrev-ref HEAD 2>/dev/null || echo "?")\` @ \`$(git -C "$PORT_DIR" rev-parse --short HEAD 2>/dev/null || echo "?")\`"
	echo "- Patch order from: $ORDER_SOURCE"
	echo
} >> "$SUM"

ANY_FAIL=0
FAILED_PATCHES=""

printf '%s\n' "$ORDER" | while IFS= read -r name; do
	[ -n "$(printf '%s' "$name" | tr -d '[:space:]')" ] || continue
	echo "::group::$name" >&2
	if ! patch_path="$(locate_patch "$name")"; then
		{
			echo "### \`$name\` — missing, skipped"
			echo
			echo "Patch file not present in the port; not part of this stack yet."
			echo
		} >> "$SUM"
		echo "SKIP missing $name" >&2
		echo "::endgroup::" >&2
		continue
	fi

	# Per-file check against the current (cumulative) tree state.
	{
		echo "### \`$name\`"
		echo
		echo "| File | git apply --check |"
		echo "|---|---|"
	} >> "$SUM"

	parts="$(split_patch "$patch_path")"
	printf '%s\n' "$parts" | while IFS="$(printf '\t')" read -r part path; do
		[ -n "${part:-}" ] || continue
		if git -C "$UPSTREAM_DIR" apply --check "$part" >/dev/null 2>&1; then
			echo "| \`$path\` | ✅ |" >> "$SUM"
		else
			reason="$(git -C "$UPSTREAM_DIR" apply --check "$part" 2>&1 | head -1 | sed 's/|/\\|/g')"
			echo "| \`$path\` | ❌ $reason |" >> "$SUM"
		fi
	done

	# Whole-patch verdict, and apply it so the next patch sees it.
	echo >> "$SUM"
	if git -C "$UPSTREAM_DIR" apply --check "$patch_path" >/dev/null 2>&1; then
		git -C "$UPSTREAM_DIR" apply "$patch_path" >/dev/null 2>&1 || true
		echo "**Result: ✅ applies cleanly** (applied to the tree for the next patch)." >> "$SUM"
	else
		echo "**Result: ❌ does not apply.** Later patches are checked against the tree without it." >> "$SUM"
		echo "FAIL $name" >> "$WORK/failed"
	fi
	echo >> "$SUM"
	echo "::endgroup::" >&2
done

if [ -f "$WORK/failed" ]; then
	ANY_FAIL=1
	FAILED_PATCHES="$(sed 's/^FAIL //' "$WORK/failed" | paste -sd',' - | sed 's/,/, /g')"
fi

{
	echo "---"
	if [ "$ANY_FAIL" -eq 1 ]; then
		echo "**Overall: ❌ FAIL** — patches needing a rebase onto \`$UPSTREAM_TAG\`: $FAILED_PATCHES"
	else
		echo "**Overall: ✅ the whole stack applies against \`$UPSTREAM_TAG\`.**"
	fi
} >> "$SUM"

cat "$SUM" > "$SUMMARY_FILE"
# Also echo the overall line to stdout when the summary went elsewhere.
if [ "$SUMMARY_FILE" != "/dev/stdout" ]; then
	tail -1 "$SUM"
fi

# Machine-readable outputs for the workflow.
if [ -n "${GITHUB_OUTPUT:-}" ]; then
	{
		echo "any_fail=$ANY_FAIL"
		echo "failed_patches=$FAILED_PATCHES"
		echo "upstream_tag=$UPSTREAM_TAG"
		echo "upstream_sha=$UPSTREAM_SHA"
	} >> "$GITHUB_OUTPUT"
fi

exit "$ANY_FAIL"
