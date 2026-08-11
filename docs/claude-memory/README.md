# Claude Code working memory

Copies of the notes Claude Code keeps about this project — the working agreement
and the project state. They live here so they travel with the repo instead of
sitting on one machine.

These files are **copies**. Claude only reads them from a specific path under
`~/.claude`, and that path encodes the absolute location of the project on the
machine. To make them active on a new computer, clone the repo and then:

```sh
# The folder name is the project's absolute path with / replaced by -.
# For a clone at /Users/alice/code/pocket, that is -Users-alice-code-pocket
SLUG="$(pwd | tr '/' '-')"
mkdir -p ~/.claude/projects/"$SLUG"/memory
cp docs/claude-memory/*.md ~/.claude/projects/"$SLUG"/memory/
```

Run that from the repo root. If the slug is wrong the files are simply not
loaded — nothing breaks, Claude just starts without the context.

To resume the *literal* conversation rather than just the notes, the transcript
is a `.jsonl` file in that same `~/.claude/projects/<slug>/` directory; copy it
across and run `claude --resume` from the repo root. Usually not worth it — the
notes here plus the git history cover it.
