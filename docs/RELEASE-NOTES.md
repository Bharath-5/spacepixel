A small update that makes the check of Intel graphics on Linux reliable.

**Which file?** `windows-x64.zip` for nearly every PC. Extract it, double-click `spacepixel.exe` and press **Start**. Windows may warn about an
unknown publisher, because the program is not signed: choose *More info*, then *Run anyway*. The [README](https://github.com/Bharath-5/spacepixel#readme) explains the results.

- **Fixed:** with Mesa's Intel driver on Linux, **Check my drivers** sometimes reported a new problem in `shader_clock`. It is a fault of the driver
  that only occurs now and then, and is now on the list of known faults.

It has not run on an AMD graphics card yet, so reports from one are very welcome.

`SHA256SUMS.txt` is for checking downloads; you do not need it.
