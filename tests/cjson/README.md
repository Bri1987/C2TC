# cJSON 官方测试

按[项目 README](../../README.md) 构建工具链和 converter 后，从仓库根目录运行。脚本从 `--build-dir` 的 CMake 缓存读取 TrustC 和 `libtc` 的路径，并用 `cc` 构建原生 C 对照。

```sh
python3 tests/cjson/run_official.py --build-only --build-dir build-trustc
python3 tests/cjson/run_official.py --run-only
```

默认用 `-O2` 跑 cJSON 1.7.18 和 Utils 的 22 个测试程序。去掉 `--build-only` 可一次构建并运行。若指定 `--out`，两步需使用同一目录。Linux 构建会刷新 `generated/` 里的核心库和 Utils。

兼容配置和用例计数见 `build/cjson-official/O2/REPORT.txt`。其中 1 项由上游忽略，另有 1 个释放后访问的测试体由上游条件编译排除。
