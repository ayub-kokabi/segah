--   xmake                        build (release by default)
--   xmake f -m debug && xmake    build the debug variant
--   xmake run                    build and run
--   xmake clean                  remove build outputs
--   xmake format                 reformat src/ with clang-format
--   xmake format-check           verify formatting (dry run)

set_project("segah")
local project_version = "2.0.0"
set_version(project_version)

local function patch_version_file(path, rules, xio)
    if not os.isfile(path) then
        return
    end
    local text = xio.readfile(path)
    if not text then
        return
    end
    local out = text
    for _, rule in ipairs(rules) do
        out = out:gsub(rule[1], rule[2])
    end
    if out ~= text then
        xio.writefile(path, out)
        print("synced version " .. project_version .. " into " .. path)
        return true
    end
    return false
end

local function sync_version_files(xio)
    local parts = {}
    for part in project_version:gmatch("[^%.]+") do
        table.insert(parts, part)
    end
    while #parts < 4 do
        table.insert(parts, "0")
    end
    local quad = table.concat(parts, ",")
    local dotted = table.concat(parts, ".")
    local triple = parts[1] .. "." .. parts[2] .. "." .. parts[3]
    local rc_rules = {
        { "FILEVERSION%s+[%d,]+", "FILEVERSION    " .. quad },
        { "PRODUCTVERSION%s+[%d,]+", "PRODUCTVERSION " .. quad },
        { '(VALUE "FileVersion",%s*")[%d%.]+(")', "%1" .. dotted .. "%2" },
        { '(VALUE "ProductVersion",%s*")[%d%.]+(")', "%1" .. dotted .. "%2" },
    }
    local root = os.projectdir()
    local changed = false
    changed = patch_version_file(path.join(root, "resources", "app.rc"), rc_rules, xio) or changed
    changed = patch_version_file(path.join(root, "resources", "setup.rc"), rc_rules, xio) or changed
    changed = patch_version_file(path.join(root, "src", "setup", "setup_resources.hpp"), {
        { '(kVersion%[%]%s*=%s*L")[%d%.]+(")', "%1" .. triple .. "%2" },
    }, xio) or changed
    return changed
end

local function clean_build_dir(xos)
    local builddir = path.join(os.projectdir(), "build")
    for _, name in ipairs({".deps", ".objs", "windows"}) do
        local dir = path.join(builddir, name)
        if xos.isdir(dir) then
            xos.rm(dir)
        end
    end
end
set_description("Windows taskbar date popover with Jalali, Gregorian and Hijri dates (C++17)")
set_allowedplats("windows")
set_encodings("utf-8")
set_languages("c++17")

add_requires("nanosvg")

set_policy("build.c++.msvc.runtime", "MT")

-- Whole-program optimization (/GL + /LTCG) is disabled on purpose: MSVC 14.52
-- LTCG emits unguarded AVX instructions (e.g. vpxor) even with /arch:SSE2,
-- which crashes with 0xC000001D on CPUs without AVX (Windows 10).

option("warnings_as_errors")
    set_default(false)
    set_showmenu(true)
    set_description("Treat compiler warnings as errors (/WX).")
option_end()

target("segah")
    set_kind("binary")
    add_rules("mode.debug", "mode.release")

    on_config(function ()
        -- A version bump changes the resources and the installer name: rebuild clean.
        if sync_version_files(io) then
            clean_build_dir(os)
        end
    end)

    add_files("src/**.cpp")
    remove_files("src/setup/**.cpp")
    add_files("resources/app.rc")

    add_includedirs("src", "src/ui", "src/graphics", "src/taskbar", "src/calendar",
                    "src/net", "src/update")
    add_defines("NOMINMAX", "UNICODE", "_UNICODE", "_WIN32_WINNT=0x0A00",
                "NTDDI_VERSION=0x0A000006", "_CRT_SECURE_NO_WARNINGS")

    add_cxflags("/EHsc", "/permissive-", "/Zc:__cplusplus", "/Zc:preprocessor",
                "/wd4100", "/wd4324", "/arch:SSE2")
    set_warnings("all", "extra")

    add_options("warnings_as_errors")
    if has_config("warnings_as_errors") then
        add_cxflags("/WX")
    end

    add_ldflags("/SUBSYSTEM:WINDOWS", "/DEBUG", "/MAP")

    add_syslinks("user32", "gdi32", "d2d1", "dwrite", "d3d11", "dxgi", "dcomp",
                 "dwmapi", "shell32", "shlwapi", "ole32", "oleaut32", "uuid",
                 "uiautomationcore", "winhttp", "advapi32", "version", "bcrypt",
                 "dbghelp", "winsqlite3")

    add_packages("nanosvg")

    after_build(function (target)
        local db = path.join(os.projectdir(), "db.sqlite")
        if os.isfile(db) then
            os.cp(db, path.join(target:targetdir(), "db.sqlite"))
        end
    end)
target_end()

target("setup")
    set_kind("binary")
    set_filename("setup-" .. project_version .. ".exe")
    add_rules("mode.debug", "mode.release")

    on_config(function ()
        sync_version_files(io)
    end)

    add_files("src/setup/**.cpp")
    add_files("src/log.cpp")
    add_files("src/setup/third_party/miniz_tinfl.c")
    add_files("resources/setup.rc")

    add_includedirs("src", "src/setup")
    add_defines("NOMINMAX", "UNICODE", "_UNICODE", "_WIN32_WINNT=0x0A00",
                "NTDDI_VERSION=0x0A000006", "_CRT_SECURE_NO_WARNINGS")

    add_cxflags("/EHsc", "/permissive-", "/Zc:__cplusplus", "/Zc:preprocessor",
                "/wd4100", "/wd4324", "/arch:SSE2")
    set_warnings("all", "extra")

    add_options("warnings_as_errors")
    if has_config("warnings_as_errors") then
        add_cxflags("/WX")
    end

    add_ldflags("/SUBSYSTEM:WINDOWS")

    add_syslinks("user32", "gdi32", "gdiplus", "shell32", "shlwapi", "ole32",
                 "uuid", "advapi32", "dbghelp", "winsqlite3")

    -- The payload (release segah.exe + db.sqlite, deflate-compressed by
    -- tools/pack_payload.py) is appended to setup.exe as an overlay by the
    -- after_link hook below. It cannot be embedded via .rc because rc
    -- compilation runs before the segah dependency is linked; after_link
    -- runs inside the link job which does wait for add_deps.
    -- Overlay layout at EOF:
    --   payload.bin: per file [u16 nameLen][name][u64 rawSize][u64 compSize]
    --                [raw deflate data]
    --   trailer: [magic "SEGAHPY2"][u64 payload size, little-endian]
    add_deps("segah")

    after_link(function (target, opt)
        local function u64le(n)
            local bytes = {}
            for _ = 1, 8 do
                bytes[#bytes + 1] = string.char(n % 256)
                n = math.floor(n / 256)
            end
            return table.concat(bytes)
        end

        local release = path.join(os.projectdir(), "build", "windows", "x64",
                                  "release")
        local db = path.join(os.projectdir(), "db.sqlite")
        if not os.isfile(db) then
            print("warning: db.sqlite not found; installer payload will lack the calendar database")
        end
        local payload_bin = path.join(os.projectdir(), "build", "payload.bin")

        local pack = path.join(os.projectdir(), "tools", "pack_payload.py")
        local cmd = string.format(
            'python "%s" "%s" "%s" "%s"', pack, release, db, payload_bin)
        local ok, out, err = os.iorun(cmd)
        if not ok then
            raise("pack_payload.py failed: %s %s", out or "", err or "")
        end
        local payload = io.readfile(payload_bin, {encoding = "binary"})

        local exe = target:targetfile()
        local magic = "SEGAHPY2"

        -- sandbox io.readfile/writefile raise on failure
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

        -- sandbox io.writefile raises on failure and returns nothing on success
        io.writefile(exe,
                     data:sub(1, keep) .. payload .. magic .. u64le(#payload),
                     {encoding = "binary"})
    end)
target_end()

task("format")
    set_category("plugin")
    set_menu {
        usage = "xmake format",
        description = "Reformat all C++ sources with clang-format."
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
            os.files(path.join(os.projectdir(), "src", "**.hpp")))
        os.execv(program, table.join({"-i"}, sources))
    end)
task_end()

task("format-check")
    set_category("plugin")
    set_menu {
        usage = "xmake format-check",
        description = "Check that all C++ sources are clang-format clean."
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
            os.files(path.join(os.projectdir(), "src", "**.hpp")))
        os.execv(program, table.join({"--dry-run", "--Werror"}, sources))
    end)
task_end()

task("tidy")
    set_category("plugin")
    set_menu {
        usage = "xmake tidy",
        description = "Run clang-tidy on all C++ sources (needs clang-tidy on PATH)."
    }
    on_run(function ()
        local program = os.getenv("CLANG_TIDY")
        if not program or not os.isfile(program) then
            for _, dir in ipairs(path.splitenv(os.getenv("PATH") or "")) do
                local candidate = path.join(dir, "clang-tidy.exe")
                if os.isfile(candidate) then
                    program = candidate
                    break
                end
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
