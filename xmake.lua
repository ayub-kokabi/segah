-- Segah — Windows 11 taskbar date popover (C++17, MSVC only)
--
--   xmake                        build (release by default)
--   xmake f -m debug && xmake    build the debug variant
--   xmake run                    build and run
--   xmake clean                  remove build outputs
--   xmake format                 reformat src/ with clang-format
--   xmake format-check           verify formatting (dry run)

set_project("segah")
set_version("1.0.0")
set_description("Windows 11 taskbar date popover with Jalali, Gregorian and Hijri dates (C++17)")
set_allowedplats("windows")
set_encodings("utf-8")
set_languages("c++17")

-- Static CRT: MultiThreaded (MT) in release, MultiThreadedDebug (MTd) in debug.
set_policy("build.c++.msvc.runtime", "MT")

-- Whole-program optimization (/GL + /LTCG) for release builds, like the old IPO setting.
if is_mode("release") then
    set_policy("build.optimization.lto", true)
end

option("warnings_as_errors")
    set_default(false)
    set_showmenu(true)
    set_description("Treat compiler warnings as errors (/WX).")
option_end()

target("segah")
    set_kind("binary")
    add_rules("mode.debug", "mode.release")

    add_files("src/**.cpp")
    remove_files("src/setup/**.cpp")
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
                 "uiautomationcore", "winhttp", "advapi32", "comctl32", "uxtheme")
target_end()

target("setup_payload_embed")
    set_kind("binary")
    set_filename("setup_payload_embed.exe")

    add_files("tools/embed_payload.cpp")
    add_includedirs("src/setup")
    add_defines("NOMINMAX", "UNICODE", "_UNICODE", "_WIN32_WINNT=0x0A00",
                "NTDDI_VERSION=0x0A000006", "_CRT_SECURE_NO_WARNINGS")
    add_cxflags("/EHsc", "/permissive-", "/Zc:__cplusplus", "/Zc:preprocessor")
    add_ldflags("/SUBSYSTEM:CONSOLE")
target_end()

target("setup")
    set_kind("binary")
    set_filename("setup.exe")
    add_rules("mode.debug", "mode.release")

    add_files("src/setup/*.cpp")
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

    -- Embed the linked segah.exe as a standard RCDATA resource after linking.
    -- A resource avoids the self-extracting overlay pattern that heuristic AV
    -- engines flag as a dropper, and rc.exe cannot see the payload earlier
    -- because it is produced by a dependency target.
    add_deps("segah", "setup_payload_embed")

    after_link(function (target, opt)
        local embed = target:dep("setup_payload_embed")
        local payload = target:dep("segah")
        assert(embed and payload, "setup payload dependencies are missing")
        os.execv(embed:targetfile(), {target:targetfile(), payload:targetfile()})
    end)
target_end()

-- The task sandbox only exposes os.execv inside on_run(), so the clang-format
-- lookup is inlined in each task instead of being shared.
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

-- Runs clang-tidy over every source using the compile database that
-- `xmake project -k compile_commands` writes into the build directory.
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
