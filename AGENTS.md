This is a Blood package (`package.blood` + `.blood` files).
Run `blood guide` for syntax/laws, `blood guide std` for typed stdlib signatures, and `blood guide list` for all topics.
Run `blood check` and `blood test` after edits (both auto-sync disk).

## 版本与发布

- 版本号：`package.blood` 的 `version`、`main.blood` 的 `version_text()` 与 `help_text()`、`cli_session_tests.blood` 的版本断言一起加一。
- 发版：`blood check`、`blood test`、`blood build kiwi.main -o build/kiwi`；提交 `发布 x.y.z：…` 直接推 main。kiwi 不单独发 GitHub Release，随 Candy 打包内置（Candy 的 `scripts/build-app.sh` 默认取 `../kiwi/build/kiwi`）。
- 改完 kiwi 后要重打 Candy 才会在桌面端生效。
