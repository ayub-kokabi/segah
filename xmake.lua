-- Segah — Jalali, Gregorian, and Hijri date popover (Windows 11 & macOS 13+, C++17)
--
--   xmake                        build (release by default)
--   xmake f -m debug && xmake    build the debug variant
--   xmake run                    build and run
--   xmake build calendar_tests   build unit tests
--   xmake run calendar_tests     run unit tests
--   xmake clean                  remove build outputs
--   xmake format                 reformat src/ with clang-format
--   xmake format-check           verify formatting (dry run)

set_project("segah")
set_version("1.0.0")
set_description("Taskbar / menu bar date popover with Jalali, Gregorian and Hijri dates (C++17)")
set_allowedplats("windows", "macosx")
set_encodings("utf-8")
set_languages("c++17")

if is_plat("windows") then
    -- Static CRT: MultiThreaded (MT) in release, MultiThreadedDebug (MTd) in debug.
    set_policy("build.c++.msvc.runtime", "MT")

    -- Whole-program optimization (/GL + /LTCG) for release builds, like the old IPO setting.
    if is_mode("release") then
        set_policy("build.optimization.lto", true)
    end
end

option("warnings_as_errors")
    set_default(false)
    set_showmenu(true)
    set_description("Treat compiler warnings as errors (/WX or -Werror).")
option_end()

if is_plat("windows") then
    target("segah")
        set_kind("binary")
        add_rules("mode.debug", "mode.release")

        add_files("src/**.cpp")
        remove_files("src/setup/**.cpp")
        remove_files("src/macos/**.cpp")
        add_files("resources/app.rc")

        add_includedirs("src", "src/ui", "src/graphics", "src/taskbar", "src/calendar")
        add_defines("NOMINMAX", "UNICODE", "_UNICODE", "_WIN32_WINNT=0x0A00",
                    "NTDDI_VERSION=0x0A000006", "_CRT_SECURE_NO_WARNINGS")

        add_cxflags("/EHsc", "/permissive-", "/Zc:__cplusplus", "/Zc:preprocessor",
                    "/wd4100", "/wd4324")
        set_warnings("all", "extra")

        add_options("warnings_as_errors")
        if has_config("warnings_as_errors") then
            add_cxflags("/WX")
        end

        add_ldflags("/SUBSYSTEM:WINDOWS")

        add_syslinks("user32", "gdi32", "d2d1", "dwrite", "d3d11", "dxgi", "dcomp",
                     "dwmapi", "shell32", "shlwapi", "ole32", "oleaut32", "uuid",
                     "uiautomationcore", "winhttp", "advapi32", "comctl32")
    target_end()

    target("setup")
        set_kind("binary")
        set_filename("setup.exe")
        add_rules("mode.debug", "mode.release")

        add_files("src/setup/**.cpp")
        add_files("resources/setup.rc")

        add_includedirs("src/setup")
        add_defines("NOMINMAX", "UNICODE", "_UNICODE", "_WIN32_WINNT=0x0A00",
                    "NTDDI_VERSION=0x0A000006", "_CRT_SECURE_NO_WARNINGS")

        add_cxflags("/EHsc", "/permissive-", "/Zc:__cplusplus", "/Zc:preprocessor",
                    "/wd4100", "/wd4324")
        set_warnings("all", "extra")

        add_options("warnings_as_errors")
        if has_config("warnings_as_errors") then
            add_cxflags("/WX")
        end

        add_ldflags("/SUBSYSTEM:WINDOWS")

        add_syslinks("user32", "gdi32", "gdiplus", "shell32", "shlwapi", "ole32",
                     "uuid", "advapi32")

        -- The payload is the release segah.exe appended to setup.exe as an overlay
        -- by the after_link hook below. It cannot be embedded via .rc because rc
        -- compilation runs before the segah dependency is linked; after_link runs
        -- inside the link job which does wait for add_deps. Layout at EOF:
        -- [segah.exe bytes][magic "SEGAHPY1"][uint64 payload size, little-endian].
        add_deps("segah")

        after_link(function (target, opt)
            local payload = path.join(os.projectdir(), "build", "windows", "x64",
                                     "release", "segah.exe")
            local exe = target:targetfile()
            local magic = "SEGAHPY1"

            -- sandbox io.readfile/writefile raise on failure
            local payloaddata = io.readfile(payload, {encoding = "binary"})
            local data = io.readfile(exe, {encoding = "binary"})

            -- strip a previously appended payload so rebuilds stay idempotent
            local keep = #data
            if #data >= 16 and data:sub(-16, -9) == magic then
                local size = 0
                for i = 0, 7 do
                    size = size + data:byte(#data - 7 + i) * 256 ^ i
                end
                if size <= keep - 16 then
                    keep = keep - 16 - size
                end
            end

            local function u64le(n)
                local bytes = {}
                for _ = 1, 8 do
                    bytes[#bytes + 1] = string.char(n % 256)
                    n = math.floor(n / 256)
                end
                return table.concat(bytes)
            end

            -- sandbox io.writefile raises on failure and returns nothing on success
            io.writefile(exe,
                         data:sub(1, keep) .. payloaddata .. magic .. u64le(#payloaddata),
                         {encoding = "binary"})
        end)
    target_end()
elseif is_plat("macosx") then
    target("segah")
        set_kind("binary")
        set_filename("Segah")
        add_rules("mode.debug", "mode.release")

        add_files("src/calendar/jalali.cpp",
                  "src/calendar/native_calendar.cpp",
                  "src/calendar/calendar_service.cpp",
                  "src/macos/**.mm")

        add_includedirs("src", "src/calendar", "src/macos")
        add_cxflags("-mmacosx-version-min=13.0", {force = true})
        add_mxflags("-std=c++17", "-fobjc-arc", "-mmacosx-version-min=13.0", {force = true})
        add_ldflags("-mmacosx-version-min=13.0", {force = true})
        set_warnings("all", "extra")

        add_options("warnings_as_errors")
        if has_config("warnings_as_errors") then
            add_cxflags("-Werror")
            add_mxflags("-Werror")
        end

        add_frameworks("Cocoa", "CoreText", "QuartzCore", "ServiceManagement", "Foundation")

        after_build(function (target)
            local targetdir = path.directory(target:targetfile())
            local app = path.join(targetdir, "Segah.app")
            local contents = path.join(app, "Contents")
            local macosdir = path.join(contents, "MacOS")
            local resdir = path.join(contents, "Resources")
            local root = os.projectdir()

            os.rm(app)
            os.mkdir(macosdir)
            os.mkdir(resdir)
            os.cp(target:targetfile(), path.join(macosdir, "Segah"))
            os.cp(path.join(root, "resources", "macos", "Info.plist"),
                  path.join(contents, "Info.plist"))
            os.cp(path.join(root, "resources", "vazirmatn-ui-regular.ttf"),
                  path.join(resdir, "vazirmatn-ui-regular.ttf"))
            os.cp(path.join(root, "resources", "segah.png"),
                  path.join(resdir, "segah.png"))

            local iconset = path.join(targetdir, "AppIcon.iconset")
            local rgbatiff = path.join(targetdir, "segah_rgba.tiff")
            local rgbapng = path.join(targetdir, "segah_rgba.png")
            local icns = path.join(resdir, "AppIcon.icns")
            os.rm(iconset)
            os.rm(rgbatiff)
            os.rm(rgbapng)
            os.mkdir(iconset)
            local srcicon = path.join(root, "resources", "segah.png")
            os.execv("sips", {"-s", "format", "tiff", srcicon, "--out", rgbatiff})
            os.execv("sips", {"-s", "format", "png", rgbatiff, "--out", rgbapng})
            for _, sz in ipairs({16, 32, 128, 256, 512}) do
                os.execv("sips", {"-s", "format", "png", "-z", tostring(sz), tostring(sz), rgbapng, "--out",
                                  path.join(iconset, string.format("icon_%dx%d.png", sz, sz))})
                os.execv("sips", {"-s", "format", "png", "-z", tostring(sz * 2), tostring(sz * 2), rgbapng, "--out",
                                  path.join(iconset, string.format("icon_%dx%d@2x.png", sz, sz))})
            end
            local ok = try { function ()
                os.execv("iconutil", {"-c", "icns", iconset, "-o", icns})
                return true
            end }
            if not ok then
                os.execv("sips", {"-s", "format", "icns", "-z", "512", "512", rgbapng, "--out", icns})
            end
            os.rm(iconset)
            os.rm(rgbatiff)
            os.rm(rgbapng)

            local identity = os.getenv("CODESIGN_IDENTITY") or "-"
            os.execv("codesign", {"--force", "--deep", "--sign", identity, app})
        end)
    target_end()
end

target("calendar_tests")
    set_kind("binary")
    set_default(false)
    add_rules("mode.debug", "mode.release")

    add_files("src/calendar/jalali.cpp",
              "src/calendar/native_calendar.cpp",
              "src/calendar/calendar_service.cpp",
              "tests/calendar_tests.cpp")
    add_includedirs("src", "src/calendar")
    set_warnings("all", "extra")
    if is_plat("windows") then
        add_defines("_CRT_SECURE_NO_WARNINGS")
        add_cxflags("/EHsc", "/permissive-", "/Zc:__cplusplus", "/Zc:preprocessor")
    end
target_end()

-- The task sandbox only exposes os.execv inside on_run(), so the clang-format
-- lookup is inlined in each task instead of being shared.
task("format")
    set_category("plugin")
    set_menu {
        usage = "xmake format",
        description = "Reformat all C++ and Objective-C++ sources with clang-format."
    }
    on_run(function ()
        local candidates = {os.getenv("CLANG_FORMAT")}
        for _, dir in ipairs(path.splitenv(os.getenv("PATH") or "")) do
            table.insert(candidates, path.join(dir, "clang-format.exe"))
            table.insert(candidates, path.join(dir, "clang-format"))
        end

        local program
        for _, candidate in ipairs(candidates) do
            if candidate and os.isfile(candidate) then
                program = candidate
                break
            end
        end
        assert(program, "clang-format was not found; run 'pip install clang-format' or set CLANG_FORMAT.")

        local sources = table.join(
            os.files(path.join(os.projectdir(), "src", "**.cpp")),
            os.files(path.join(os.projectdir(), "src", "**.hpp")),
            os.files(path.join(os.projectdir(), "src", "**.mm")),
            os.files(path.join(os.projectdir(), "tests", "**.cpp")))
        os.execv(program, table.join({"-i"}, sources))
    end)
task_end()

task("format-check")
    set_category("plugin")
    set_menu {
        usage = "xmake format-check",
        description = "Check that all C++ and Objective-C++ sources are clang-format clean."
    }
    on_run(function ()
        local candidates = {os.getenv("CLANG_FORMAT")}
        for _, dir in ipairs(path.splitenv(os.getenv("PATH") or "")) do
            table.insert(candidates, path.join(dir, "clang-format.exe"))
            table.insert(candidates, path.join(dir, "clang-format"))
        end

        local program
        for _, candidate in ipairs(candidates) do
            if candidate and os.isfile(candidate) then
                program = candidate
                break
            end
        end
        assert(program, "clang-format was not found; run 'pip install clang-format' or set CLANG_FORMAT.")

        local sources = table.join(
            os.files(path.join(os.projectdir(), "src", "**.cpp")),
            os.files(path.join(os.projectdir(), "src", "**.hpp")),
            os.files(path.join(os.projectdir(), "src", "**.mm")),
            os.files(path.join(os.projectdir(), "tests", "**.cpp")))
        os.execv(program, table.join({"--dry-run", "--Werror"}, sources))
    end)
task_end()

-- Runs clang-tidy over every source using the compile database that
-- `xmake project -k compile_commands` writes into the build directory.
task("tidy")
    set_category("plugin")
    set_menu {
        usage = "xmake tidy",
        description = "Run clang-tidy on all C++ sources (needs clang-tidy on PATH)."
    }
    on_run(function ()
        local candidates = {os.getenv("CLANG_TIDY")}
        for _, dir in ipairs(path.splitenv(os.getenv("PATH") or "")) do
            table.insert(candidates, path.join(dir, "clang-tidy.exe"))
            table.insert(candidates, path.join(dir, "clang-tidy"))
        end

        local program
        for _, candidate in ipairs(candidates) do
            if candidate and os.isfile(candidate) then
                program = candidate
                break
            end
        end
        assert(program, "clang-tidy was not found; install LLVM or set CLANG_TIDY.")

        os.exec("xmake project -k compile_commands")
        local sources = table.join(
            os.files(path.join(os.projectdir(), "src", "**.cpp")),
            os.files(path.join(os.projectdir(), "src", "**.hpp")))
        os.execv(program,
                 table.join({"-p", os.projectdir(), "--extra-arg=-Wno-unused-command-line-argument"},
                            sources))
    end)
task_end()
