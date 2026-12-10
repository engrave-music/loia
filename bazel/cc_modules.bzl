"""Canonical zero-scan C++20/23 module build rules for Bazel + Clang (xclang).

Design goals:
- ZERO clang-scan-deps / scan_deps.bat / CppDepsScanning / CppAggregateDdi / CppGenModmap actions.
- Static module dependency propagation via CcModuleInfo depsets of (name, pcm, src, embedded, headers)
  structs, including transparent propagation through intermediate stock `cc_library` / `alias` /
  `label_flag` wrappers via a lightweight analysis-only aspect (public `deps` only).
- Single-pass (`two_phase = False`, default, mnemonic `CppCompile`) OR two-phase BMI-first
  pipelining (`two_phase = True`, mnemonics `CppModulePrecompile` + `CppModuleCodegen`) so
  consumers start compiling against Reduced BMIs while module codegen runs in parallel.
- Windows 32 KB command-line safety via zero-cost `@<unit>.modmap.rsp` response files.
- External-repo safe `includes` (mapped to `system_includes` for external repos) and `quote_includes`.
- Private headers in `srcs`, first-class `implementation_deps` (headers + private/internal
  partition PCMs visible only to `.cpp` impl units, `internal_partitions`, and linking),
  intra-target `partitions` (public/interface) and `internal_partitions` (non-exported
  implementation partitions `module M:part;` hidden from `CcModuleInfo`), `interface_copts` / `impl_copts`,
- Precise BMI & header input pruning via `depprune` + Bazel `unused_inputs_list` (controlled by
  `--@loia//bazel:prune_module_inputs`, default `True`), skipping recompilation when unused
  transitive BMIs or headers change across `CppCompile`, `CppModulePrecompile`, and `CppModuleCodegen`.
  `embed_sources = "auto"|"never"|"always"` (`"auto"` embeds sources via
  `-fmodules-embed-all-files` for sandbox/diagnostic soundness; `"never"` stages
  non-embedded sources onto consuming actions), `additional_compiler_inputs`, `additional_linker_inputs`, `data`, `env`/`env_inherit`,
  `$(location)`/`$(execpath)` expansion, ASan runtime DLL toolchain wiring, PDB output detection,
  and `OutputGroupInfo` parity (`pdb_file`, `runtime_dynamic_libraries`, `compilation_outputs`,
  `transitive_pcms`).
"""

load("@rules_cc//cc:action_names.bzl", "ACTION_NAMES")
load("@rules_cc//cc:defs.bzl", "CcInfo", "cc_common")
load("@rules_cc//cc:find_cc_toolchain.bzl", "find_cc_toolchain", "use_cc_toolchain")

CcModuleInfo = provider(
    doc = "Propagates transitive C++20/23 module BMI (.pcm) artifacts without dynamic dependency scanning.",
    fields = {
        "direct_modules": "List of struct(name, pcm, src, embedded, headers) produced directly by this target.",
        "transitive_modules": "Postorder depset of struct(name, pcm, src, embedded, headers) for all transitive module dependencies.",
    },
)

_CcModulePropagationInfo = provider(
    doc = "Internal provider propagated across intermediate stock cc_library/alias/label_flag wrappers.",
    fields = {
        "transitive_modules": "Postorder depset of CcModuleInfo module entries reachable via public deps.",
    },
)

def _cc_module_propagation_aspect_impl(target, ctx):
    if CcModuleInfo in target:
        return [_CcModulePropagationInfo(transitive_modules = target[CcModuleInfo].transitive_modules)]
    transitive_sets = []
    if hasattr(ctx.rule.attr, "deps"):
        for dep in ctx.rule.attr.deps:
            if CcModuleInfo in dep:
                transitive_sets.append(dep[CcModuleInfo].transitive_modules)
            elif _CcModulePropagationInfo in dep:
                transitive_sets.append(dep[_CcModulePropagationInfo].transitive_modules)
    return [_CcModulePropagationInfo(transitive_modules = depset(transitive = transitive_sets, order = "postorder"))]

_cc_module_propagation_aspect = aspect(
    implementation = _cc_module_propagation_aspect_impl,
    # Explicitly walk ONLY public `deps`, never `implementation_deps`.
    attr_aspects = ["deps"],
)

_HEADER_EXTENSIONS = {
    "h": True,
    "hh": True,
    "hpp": True,
    "hxx": True,
    "inl": True,
    "inc": True,
    "ipp": True,
}

_INTERFACE_EXTENSIONS = [".cppm", ".ixx", ".ccm"]

_SRC_EXTENSIONS = [
    ".cpp",
    ".cc",
    ".cxx",
    ".c",
    ".h",
    ".hh",
    ".hpp",
    ".hxx",
    ".inl",
    ".inc",
    ".ipp",
]

_CC_RUNTIMES_TOOLCHAIN = "@bazel_tools//tools/cpp:cc_runtimes_toolchain_type"
_CC_TEST_TOOLCHAIN_TYPE = "@bazel_tools//tools/cpp:test_runner_toolchain_type"

_PruneInputsInfo = provider(
    doc = "Value of the `prune_module_inputs` build setting.",
    fields = {"enabled": "Whether compile actions emit unused_inputs_list."},
)

def _prune_inputs_flag_impl(ctx):
    return [_PruneInputsInfo(enabled = ctx.build_setting_value)]

prune_inputs_flag = rule(
    implementation = _prune_inputs_flag_impl,
    build_setting = config.bool(flag = True),
    doc = "Boolean flag: prune unused BMIs/headers from compile action cache keys.",
)

def _sanitize_name(name):
    return (
        name
            .replace(":", "__part__")
            .replace(".", "_")
            .replace("/", "_")
            .replace("\\", "_")
            .replace("-", "_")
    )

def _join_path(parts):
    clean = []
    for p in parts:
        if p and p != ".":
            clean.append(p.strip("/"))
    return "/".join(clean) if clean else "."

def _validate_module_name(name, label, require_partition = False, expected_primary = None, attr_name = "partitions"):
    if not name or name.strip() != name or " " in name:
        fail("Invalid C++ module name '%s' on %s" % (name, label))
    if ":" in name:
        parts = name.split(":")
        if len(parts) != 2 or not parts[0] or not parts[1]:
            fail("Invalid C++ module partition name '%s' on %s (expected 'Primary:Part')" % (name, label))
        if expected_primary and parts[0] != expected_primary:
            fail(
                "Partition '%s' on %s does not belong to primary module '%s'" % (
                    name,
                    label,
                    expected_primary,
                ),
            )
    elif require_partition:
        fail("Entry '%s' in %s on %s must be a partition name containing ':' (e.g. 'M:part')" % (name, attr_name, label))

def _declare_obj(ctx, kind, src_file):
    rel = _sanitize_name(src_file.short_path)
    return ctx.actions.declare_file("_objs/%s/%s_%s.o" % (ctx.label.name, kind, rel))

def _declare_pcm(ctx, module_name):
    return ctx.actions.declare_file("_pcms/%s/%s.pcm" % (ctx.label.name, _sanitize_name(module_name)))

def _declare_full_pcm(ctx, module_name):
    return ctx.actions.declare_file("_pcms/%s/%s.full.pcm" % (ctx.label.name, _sanitize_name(module_name)))

def _write_modmap_rsp(ctx, tag, module_entries):
    if not module_entries:
        return None
    rsp = ctx.actions.declare_file("_modmaps/%s/%s.modmap.rsp" % (ctx.label.name, _sanitize_name(tag)))
    lines = [
        "-fmodule-file=%s=%s" % (entry.name, entry.pcm.path.replace("\\", "/"))
        for entry in module_entries
    ]
    ctx.actions.write(output = rsp, content = "\n".join(lines) + "\n")
    return rsp

def _collect_module_deps(deps):
    transitive_sets = []
    for dep in deps:
        if CcModuleInfo in dep:
            transitive_sets.append(dep[CcModuleInfo].transitive_modules)
        elif _CcModulePropagationInfo in dep:
            transitive_sets.append(dep[_CcModulePropagationInfo].transitive_modules)
    merged = depset(transitive = transitive_sets, order = "postorder")
    seen = {}
    ordered = []
    for entry in merged.to_list():
        prev = seen.get(entry.name)
        if prev != None:
            if prev.pcm.path != entry.pcm.path:
                fail(
                    "Duplicate C++ module '%s' provided by conflicting PCMs: %s vs %s" % (
                        entry.name,
                        prev.pcm.path,
                        entry.pcm.path,
                    ),
                )
        else:
            seen[entry.name] = entry
            ordered.append(entry)
    return ordered, merged

def _dedupe_modules(entries, label):
    seen = {}
    ordered = []
    for entry in entries:
        prev = seen.get(entry.name)
        if prev != None:
            if prev.pcm.path != entry.pcm.path:
                fail(
                    "Duplicate C++ module '%s' on %s provided by conflicting PCMs: %s vs %s" % (
                        entry.name,
                        label,
                        prev.pcm.path,
                        entry.pcm.path,
                    ),
                )
        else:
            seen[entry.name] = entry
            ordered.append(entry)
    return ordered

def _configure_features(ctx, cc_toolchain):
    unsupported = list(ctx.disabled_features) + [
        "module_maps",
        "layering_check",
        "parse_headers",
        "cpp_modules",
        "modules_embed_all_files",
    ]
    return cc_common.configure_features(
        ctx = ctx,
        cc_toolchain = cc_toolchain,
        requested_features = ctx.features,
        unsupported_features = unsupported,
    )

def _should_embed_sources(ctx):
    mode = ctx.attr.embed_sources
    if mode == "never":
        return False
    # Embed sources by default ("auto" and "always", matching Bazel rules_cc's
    # `modules_embed_all_files` default) so Clang never fails in sandboxed/remote
    # builds when opening imported .cppm files for diagnostics, builtins, or -g.
    return True

def _collect_unembedded_source_inputs(module_entries):
    extra_direct = []
    extra_transitive = []
    for entry in module_entries:
        if not entry.embedded:
            extra_direct.append(entry.src)
            extra_transitive.append(entry.headers)
    return extra_direct, extra_transitive

def _use_pic(cc_toolchain, feature_configuration):
    # Compile PIC objects whenever the toolchain requires/supports PIC for dynamic libraries.
    # Passing compiled PIC objects as both `objects` and `pic_objects` avoids duplicate
    # compiles while satisfying standard opt, --force_pic, fastbuild/asan, dbg, and Linux
    # PIC archive consumers without touching private CppConfiguration APIs.
    return cc_toolchain.needs_pic_for_dynamic_libraries(feature_configuration = feature_configuration)

def _expand_flags(ctx, flags, location_targets):
    return [ctx.expand_location(flag, targets = location_targets) for flag in flags]

def _split_srcs(src_files):
    private_hdrs = []
    compilable = []
    for f in src_files:
        if f.extension in _HEADER_EXTENSIONS:
            private_hdrs.append(f)
        else:
            compilable.append(f)
    return private_hdrs, compilable

def _build_compilation_contexts(ctx):
    ws_root = ctx.label.workspace_root
    pkg = ctx.label.package
    bin_dir = ctx.bin_dir.path

    include_dirs = []
    for inc in ctx.attr.includes:
        pkg_rel = _join_path([pkg, "" if inc in ("", ".") else inc])
        src_inc = _join_path([ws_root, "" if pkg_rel == "." else pkg_rel])
        bin_inc = _join_path([bin_dir, ws_root, "" if pkg_rel == "." else pkg_rel])
        include_dirs.append(src_inc)
        include_dirs.append(bin_inc)

    quote_dirs = [
        _join_path([ws_root]),
        _join_path([bin_dir, ws_root]),
    ]
    hdr_files = ctx.files.hdrs + ctx.files.textual_hdrs

    # Match rules_cc: external-repo `includes` go into `system_includes` (-isystem)
    # so external headers do not trip downstream -Werror warnings.
    if ws_root:
        own_public_ctx = cc_common.create_compilation_context(
            headers = depset(hdr_files),
            system_includes = depset(include_dirs),
            quote_includes = depset(quote_dirs),
            defines = depset(ctx.attr.defines),
        )
    else:
        own_public_ctx = cc_common.create_compilation_context(
            headers = depset(hdr_files),
            includes = depset(include_dirs),
            quote_includes = depset(quote_dirs),
            defines = depset(ctx.attr.defines),
        )
    exported_comp_ctx = cc_common.merge_compilation_contexts(
        compilation_contexts = [own_public_ctx] + [dep[CcInfo].compilation_context for dep in ctx.attr.deps],
    )
    if ctx.attr.implementation_deps:
        impl_comp_ctx = cc_common.merge_compilation_contexts(
            compilation_contexts = [exported_comp_ctx] + [dep[CcInfo].compilation_context for dep in ctx.attr.implementation_deps],
        )
    else:
        impl_comp_ctx = exported_comp_ctx
    return exported_comp_ctx, impl_comp_ctx

def _sys_includes(comp_ctx):
    sys_inc = [comp_ctx.system_includes]
    if hasattr(comp_ctx, "external_includes"):
        sys_inc.append(comp_ctx.external_includes)
    return depset(transitive = sys_inc)

def _strip_dash_c(cmd_line, src_path):
    # Remove the single "-c" token immediately preceding src_path so `--precompile`
    # does not trigger `-Wunused-command-line-argument` under `-Werror`.
    out = []
    n = len(cmd_line)
    for i in range(n):
        if cmd_line[i] == "-c" and i + 1 < n and cmd_line[i + 1] == src_path:
            continue
        out.append(cmd_line[i])
    return out

def _prune_enabled(ctx):
    return ctx.attr._prune_inputs[_PruneInputsInfo].enabled

def _prune_headers_enabled(ctx):
    return ctx.attr._prune_headers[_PruneInputsInfo].enabled

def _run_compile(
        ctx,
        compiler,
        cmd_line,
        env,
        inputs,
        outputs,
        mnemonic,
        progress_message,
        prune_files = [],
        prune_sets = [],
        paired_entries = [],
        unused_from = None,
        module_file_deps = True):
    """Registers one compiler action, pruning unused BMIs/headers when enabled.

    With pruning, the compile runs under `depprune`, which adds Clang's `-MD`
    dependency file and reports every `prune_files`/`prune_sets` input absent
    from it as a Bazel `unused_inputs_list`. Bazel then skips re-running the
    action when only those inputs change. Clang loads `-fmodule-file=` BMIs
    lazily, so the dependency file lists exactly the BMIs this compile read
    (direct imports plus everything they import, exported or not).

    `unused_from` instead intersects another action's unused list with this
    action's `prune_files`/`prune_sets` to emit this action's own declared
    `unused_inputs_list` output, for actions (BMI codegen) that cannot emit a
    dependency file themselves but read a subset of that action's inputs.

    Returns the unused-inputs file, or None when pruning is off or inapplicable.
    """
    if not _prune_enabled(ctx) or (not prune_files and not prune_sets):
        ctx.actions.run(
            executable = compiler,
            arguments = cmd_line,
            env = env,
            inputs = inputs,
            outputs = outputs,
            mnemonic = mnemonic,
            progress_message = progress_message,
        )
        return None

    if unused_from != None:
        unused = ctx.actions.declare_file(outputs[0].basename + ".unused", sibling = outputs[0])
        wrapper_args = ctx.actions.args()
        wrapper_args.use_param_file("@%s", use_always = True)
        wrapper_args.set_param_file_format("multiline")
        wrapper_args.add("--unused-from=" + unused_from.path)
        wrapper_args.add("--output=" + unused.path)
        wrapper_args.add_all(prune_files)
        wrapper_args.add_all(depset(transitive = prune_sets))

        ctx.actions.run(
            executable = ctx.executable._depprune,
            arguments = [wrapper_args, "--", compiler] + cmd_line,
            env = env,
            inputs = depset(direct = [unused_from], transitive = [inputs]),
            outputs = outputs + [unused],
            mnemonic = mnemonic,
            progress_message = progress_message,
            unused_inputs_list = unused,
        )
        return unused

    unused = ctx.actions.declare_file(outputs[0].basename + ".unused", sibling = outputs[0])
    depfile = unused.path + ".d"
    dep_flags = ["-MD", "-MF", depfile]
    if module_file_deps:
        dep_flags.append("-fmodule-file-deps")

    wrapper_args = ctx.actions.args()
    wrapper_args.use_param_file("@%s", use_always = True)
    wrapper_args.set_param_file_format("multiline")
    wrapper_args.add("--depfile=" + depfile)
    wrapper_args.add("--output=" + unused.path)
    wrapper_args.add_all(prune_files)
    wrapper_args.add_all(depset(transitive = prune_sets))
    prune_hdrs = _prune_headers_enabled(ctx)
    for entry in paired_entries:
        wrapper_args.add("--keep-if-used=" + entry.pcm.path + "=" + entry.src.path)
        if prune_hdrs:
            for hdr in entry.headers.to_list():
                wrapper_args.add("--keep-if-used=" + entry.pcm.path + "=" + hdr.path)

    ctx.actions.run(
        executable = ctx.executable._depprune,
        arguments = [wrapper_args, "--", compiler] + cmd_line + dep_flags,
        env = env,
        inputs = inputs,
        outputs = outputs + [unused],
        mnemonic = mnemonic,
        progress_message = progress_message,
        unused_inputs_list = unused,
    )
    return unused

def _compile_source_unit(
        ctx,
        cc_toolchain,
        feature_configuration,
        comp_ctx,
        src_file,
        obj_file,
        module_entries,
        modmap_rsp,
        private_hdrs,
        expanded_copts,
        extra_copts,
        use_pic,
        is_c = False):
    action_name = ACTION_NAMES.c_compile if is_c else ACTION_NAMES.cpp_compile
    compiler = cc_common.get_tool_for_action(
        feature_configuration = feature_configuration,
        action_name = action_name,
    )

    if is_c:
        lang_flags = list(ctx.fragments.cpp.copts) + list(ctx.fragments.cpp.conlyopts)
    else:
        lang_flags = list(ctx.fragments.cpp.copts) + list(ctx.fragments.cpp.cxxopts)

    mod_flags = []
    prune_hdrs = _prune_headers_enabled(ctx)
    direct_inputs = [src_file] + private_hdrs + ctx.files.additional_compiler_inputs
    transitive_inputs = [cc_toolchain.all_files, comp_ctx.headers]
    prune_files = list(private_hdrs) if prune_hdrs else []
    prune_sets = [comp_ctx.headers] if prune_hdrs else []
    unembedded_entries = []

    user_flags = lang_flags + expanded_copts + extra_copts
    if not is_c and modmap_rsp != None:
        mod_flags.append("@" + modmap_rsp.path)
        direct_inputs.append(modmap_rsp)
        for entry in module_entries:
            direct_inputs.append(entry.pcm)
            prune_files.append(entry.pcm)
            if not entry.embedded:
                unembedded_entries.append(entry)
        src_direct, src_trans = _collect_unembedded_source_inputs(module_entries)
        direct_inputs.extend(src_direct)
        transitive_inputs.extend(src_trans)
        prune_files.extend(src_direct)
        if prune_hdrs:
            prune_sets.extend(src_trans)

    user_flags = user_flags + mod_flags

    variables = cc_common.create_compile_variables(
        feature_configuration = feature_configuration,
        cc_toolchain = cc_toolchain,
        user_compile_flags = user_flags,
        source_file = src_file.path,
        output_file = obj_file.path,
        use_pic = use_pic,
        include_directories = comp_ctx.includes,
        quote_include_directories = comp_ctx.quote_includes,
        system_include_directories = _sys_includes(comp_ctx),
        framework_include_directories = comp_ctx.framework_includes,
        preprocessor_defines = depset(
            direct = ctx.attr.local_defines,
            transitive = [comp_ctx.defines],
        ),
    )

    cmd_line = cc_common.get_memory_inefficient_command_line(
        feature_configuration = feature_configuration,
        action_name = action_name,
        variables = variables,
    )
    env = cc_common.get_environment_variables(
        feature_configuration = feature_configuration,
        action_name = action_name,
        variables = variables,
    )

    _run_compile(
        ctx,
        compiler = compiler,
        cmd_line = cmd_line,
        env = env,
        inputs = depset(
            direct = direct_inputs,
            transitive = transitive_inputs,
        ),
        outputs = [obj_file],
        mnemonic = "CppCompile",
        progress_message = "Compiling " + src_file.short_path,
        prune_files = prune_files,
        prune_sets = prune_sets,
        paired_entries = unembedded_entries,
        module_file_deps = not is_c,
    )

def _compile_interface_unit(
        ctx,
        cc_toolchain,
        feature_configuration,
        comp_ctx,
        src_file,
        module_name,
        obj_file,
        pcm_file,
        module_entries,
        modmap_rsp,
        private_hdrs,
        expanded_copts,
        expanded_interface_copts,
        use_pic,
        embedded):
    action_name = ACTION_NAMES.cpp_compile
    compiler = cc_common.get_tool_for_action(
        feature_configuration = feature_configuration,
        action_name = action_name,
    )
    lang_flags = list(ctx.fragments.cpp.copts) + list(ctx.fragments.cpp.cxxopts)
    base_user_flags = lang_flags + expanded_copts + expanded_interface_copts

    rsp_flags = []
    pcm_inputs = []
    prune_pcms = [entry.pcm for entry in module_entries]
    unembedded_entries = []
    if modmap_rsp != None:
        rsp_flags.append("@" + modmap_rsp.path)
        pcm_inputs.append(modmap_rsp)
        pcm_inputs.extend(prune_pcms)
        unembedded_entries = [entry for entry in module_entries if not entry.embedded]

    src_direct, src_trans = _collect_unembedded_source_inputs(module_entries)
    embed_flags = ["-Xclang", "-fmodules-embed-all-files"] if embedded else []
    prune_hdrs = _prune_headers_enabled(ctx)
    iface_prune_files = prune_pcms + src_direct + (list(private_hdrs) if prune_hdrs else [])
    iface_prune_sets = ([comp_ctx.headers] + src_trans) if prune_hdrs else []

    if not ctx.attr.two_phase:
        # Single-pass: emit both .pcm (Reduced BMI by default on Clang 23) and .o in one Clang call.
        mod_flags = [
            "-x",
            "c++-module",
            "-fmodule-output=" + pcm_file.path,
        ] + embed_flags
        if not ctx.attr.reduced_bmi:
            mod_flags.append("-fno-modules-reduced-bmi")
        user_flags = base_user_flags + mod_flags + rsp_flags

        variables = cc_common.create_compile_variables(
            feature_configuration = feature_configuration,
            cc_toolchain = cc_toolchain,
            user_compile_flags = user_flags,
            source_file = src_file.path,
            output_file = obj_file.path,
            use_pic = use_pic,
            include_directories = comp_ctx.includes,
            quote_include_directories = comp_ctx.quote_includes,
            system_include_directories = _sys_includes(comp_ctx),
            framework_include_directories = comp_ctx.framework_includes,
            preprocessor_defines = depset(
                direct = ctx.attr.local_defines,
                transitive = [comp_ctx.defines],
            ),
        )
        cmd_line = cc_common.get_memory_inefficient_command_line(
            feature_configuration = feature_configuration,
            action_name = action_name,
            variables = variables,
        )
        env = cc_common.get_environment_variables(
            feature_configuration = feature_configuration,
            action_name = action_name,
            variables = variables,
        )
        _run_compile(
            ctx,
            compiler = compiler,
            cmd_line = cmd_line,
            env = env,
            inputs = depset(
                direct = [src_file] + private_hdrs + ctx.files.additional_compiler_inputs + pcm_inputs + src_direct,
                transitive = [cc_toolchain.all_files, comp_ctx.headers] + src_trans,
            ),
            outputs = [obj_file, pcm_file],
            mnemonic = "CppCompile",
            progress_message = "Compiling C++ module " + src_file.short_path,
            prune_files = iface_prune_files,
            prune_sets = iface_prune_sets,
            paired_entries = unembedded_entries,
        )
        return

    # Two-phase BMI-first pipelining:
    #   Phase 1 (`CppModulePrecompile`): frontend-only precompile emitting Reduced BMI (`pcm_file`)
    #   for immediate downstream fan-out + Full BMI (`full_pcm_file`) for backend codegen.
    #   Phase 2 (`CppModuleCodegen`): compiles `full_pcm_file` -> `obj_file` in parallel with consumers.
    if ctx.attr.reduced_bmi:
        full_pcm_file = _declare_full_pcm(ctx, module_name)
        precompile_flags = [
            "-x",
            "c++-module",
            "--precompile",
            "-fmodules-reduced-bmi",
            "-fmodule-output=" + pcm_file.path,
        ] + embed_flags
        precompile_outputs = [full_pcm_file, pcm_file]
    else:
        full_pcm_file = pcm_file
        precompile_flags = [
            "-x",
            "c++-module",
            "--precompile",
            "-fno-modules-reduced-bmi",
        ] + embed_flags
        precompile_outputs = [pcm_file]

    precompile_user_flags = base_user_flags + precompile_flags + rsp_flags
    precompile_vars = cc_common.create_compile_variables(
        feature_configuration = feature_configuration,
        cc_toolchain = cc_toolchain,
        user_compile_flags = precompile_user_flags,
        source_file = src_file.path,
        output_file = full_pcm_file.path,
        use_pic = use_pic,
        include_directories = comp_ctx.includes,
        quote_include_directories = comp_ctx.quote_includes,
        system_include_directories = _sys_includes(comp_ctx),
        framework_include_directories = comp_ctx.framework_includes,
        preprocessor_defines = depset(
            direct = ctx.attr.local_defines,
            transitive = [comp_ctx.defines],
        ),
    )
    precompile_cmd = _strip_dash_c(
        cc_common.get_memory_inefficient_command_line(
            feature_configuration = feature_configuration,
            action_name = action_name,
            variables = precompile_vars,
        ),
        src_file.path,
    )
    precompile_env = cc_common.get_environment_variables(
        feature_configuration = feature_configuration,
        action_name = action_name,
        variables = precompile_vars,
    )
    precompile_unused = _run_compile(
        ctx,
        compiler = compiler,
        cmd_line = precompile_cmd,
        env = precompile_env,
        inputs = depset(
            direct = [src_file] + private_hdrs + ctx.files.additional_compiler_inputs + pcm_inputs + src_direct,
            transitive = [cc_toolchain.all_files, comp_ctx.headers] + src_trans,
        ),
        outputs = precompile_outputs,
        mnemonic = "CppModulePrecompile",
        progress_message = "Precompiling C++ module " + src_file.short_path,
        prune_files = iface_prune_files,
        prune_sets = iface_prune_sets,
        paired_entries = unembedded_entries,
    )

    codegen_user_flags = base_user_flags + rsp_flags + ["-Wno-unused-command-line-argument"]
    codegen_vars = cc_common.create_compile_variables(
        feature_configuration = feature_configuration,
        cc_toolchain = cc_toolchain,
        user_compile_flags = codegen_user_flags,
        source_file = full_pcm_file.path,
        output_file = obj_file.path,
        use_pic = use_pic,
    )
    codegen_cmd = cc_common.get_memory_inefficient_command_line(
        feature_configuration = feature_configuration,
        action_name = action_name,
        variables = codegen_vars,
    )
    codegen_env = cc_common.get_environment_variables(
        feature_configuration = feature_configuration,
        action_name = action_name,
        variables = codegen_vars,
    )

    codegen_direct = [full_pcm_file] + pcm_inputs + src_direct
    codegen_transitive = [cc_toolchain.all_files] + src_trans
    codegen_prune_files = list(prune_pcms) + list(src_direct)
    codegen_prune_sets = list(src_trans) if prune_hdrs else []
    if not embedded:
        codegen_direct.extend([src_file] + private_hdrs + ctx.files.additional_compiler_inputs)
        codegen_transitive.append(comp_ctx.headers)
        if prune_hdrs:
            codegen_prune_files.extend(private_hdrs)
            codegen_prune_sets.append(comp_ctx.headers)

    # Codegen from a BMI emits no dependency file, but it loads exactly the module
    # files recorded in the full BMI, i.e. the ones the precompile loaded, and reads
    # sources only for what the precompile read. Intersect the precompile's unused
    # list with codegen's prunable inputs to write codegen's own unused_inputs_list.
    if precompile_unused == None:
        codegen_prune_files = []
        codegen_prune_sets = []
    _run_compile(
        ctx,
        compiler = compiler,
        cmd_line = codegen_cmd,
        env = codegen_env,
        inputs = depset(
            direct = codegen_direct,
            transitive = codegen_transitive,
        ),
        outputs = [obj_file],
        mnemonic = "CppModuleCodegen",
        progress_message = "Codegen C++ module " + src_file.short_path,
        prune_files = codegen_prune_files,
        prune_sets = codegen_prune_sets,
        unused_from = precompile_unused,
    )

def _compile_all_units(ctx, cc_toolchain, feature_configuration, exported_comp_ctx, impl_comp_ctx, location_targets):
    dep_modules, dep_modules_depset = _collect_module_deps(ctx.attr.deps)
    impl_only_modules, _ = _collect_module_deps(ctx.attr.implementation_deps)

    private_hdrs, compilable_srcs = _split_srcs(ctx.files.srcs)
    expanded_copts = _expand_flags(ctx, ctx.attr.copts, location_targets)
    expanded_iface_copts = _expand_flags(ctx, ctx.attr.interface_copts, location_targets)
    expanded_impl_copts = _expand_flags(ctx, ctx.attr.impl_copts, location_targets)

    direct_modules = []
    compiled_objs = []
    use_pic = _use_pic(cc_toolchain, feature_configuration)
    embedded = _should_embed_sources(ctx)
    iface_debug_headers = (
        depset() if embedded else depset(
            direct = private_hdrs + ctx.files.additional_compiler_inputs,
            transitive = [exported_comp_ctx.headers],
        )
    )

    iface_file = ctx.file.interface if hasattr(ctx.file, "interface") else None
    mod_name = ctx.attr.module_name if hasattr(ctx.attr, "module_name") else ""
    if iface_file != None:
        if not mod_name:
            fail("module_name must be set when interface is provided on %s" % ctx.label)
        _validate_module_name(mod_name, ctx.label, require_partition = False)
    elif mod_name:
        fail("interface must be provided when module_name='%s' is set on %s" % (mod_name, ctx.label))

    expected_primary = mod_name if (mod_name and ":" not in mod_name) else None

    # Validate own partition/module names against dep_modules before registering actions
    # so self-collisions fail loudly even when a target has no srcs.
    known_mod_names = {entry.name: entry.pcm.path for entry in dep_modules}

    # 1. Compile intra-target partitions in declaration order (later partitions can import earlier ones).
    #    Interfaces NEVER see implementation_deps.
    partition_modules = []
    if hasattr(ctx.attr, "partitions"):
        for part_target, part_name in ctx.attr.partitions.items():
            _validate_module_name(
                part_name,
                ctx.label,
                require_partition = True,
                expected_primary = expected_primary,
            )
            if part_name in known_mod_names:
                fail(
                    "Duplicate C++ module '%s' on %s: already provided by %s" % (
                        part_name,
                        ctx.label,
                        known_mod_names[part_name],
                    ),
                )
            part_files = part_target.files.to_list()
            if len(part_files) != 1:
                fail("Each entry in partitions must reference exactly one .cppm file, got: %s" % part_files)
            part_src = part_files[0]
            part_pcm = _declare_pcm(ctx, part_name)
            part_obj = _declare_obj(ctx, "part", part_src)
            part_dep_mods = _dedupe_modules(dep_modules + partition_modules, ctx.label)
            part_rsp = _write_modmap_rsp(ctx, "part_" + part_name, part_dep_mods)
            _compile_interface_unit(
                ctx = ctx,
                cc_toolchain = cc_toolchain,
                feature_configuration = feature_configuration,
                comp_ctx = exported_comp_ctx,
                src_file = part_src,
                module_name = part_name,
                obj_file = part_obj,
                pcm_file = part_pcm,
                module_entries = part_dep_mods,
                modmap_rsp = part_rsp,
                private_hdrs = private_hdrs,
                expanded_copts = expanded_copts,
                expanded_interface_copts = expanded_iface_copts,
                use_pic = use_pic,
                embedded = embedded,
            )
            entry = struct(
                name = part_name,
                pcm = part_pcm,
                src = part_src,
                embedded = embedded,
                headers = iface_debug_headers,
            )
            known_mod_names[part_name] = part_pcm.path
            partition_modules.append(entry)
            direct_modules.append(entry)
            compiled_objs.append(part_obj)

    # 2. Compile primary module interface unit (or cross-target partition target).
    primary_modules = []
    if iface_file != None:
        if mod_name in known_mod_names:
            fail(
                "Duplicate C++ module '%s' on %s: already provided by %s" % (
                    mod_name,
                    ctx.label,
                    known_mod_names[mod_name],
                ),
            )
        iface_pcm = _declare_pcm(ctx, mod_name)
        iface_obj = _declare_obj(ctx, "iface", iface_file)
        iface_dep_mods = _dedupe_modules(dep_modules + partition_modules, ctx.label)
        iface_rsp = _write_modmap_rsp(ctx, "iface_" + mod_name, iface_dep_mods)
        _compile_interface_unit(
            ctx = ctx,
            cc_toolchain = cc_toolchain,
            feature_configuration = feature_configuration,
            comp_ctx = exported_comp_ctx,
            src_file = iface_file,
            module_name = mod_name,
            obj_file = iface_obj,
            pcm_file = iface_pcm,
            module_entries = iface_dep_mods,
            modmap_rsp = iface_rsp,
            private_hdrs = private_hdrs,
            expanded_copts = expanded_copts,
            expanded_interface_copts = expanded_iface_copts,
            use_pic = use_pic,
            embedded = embedded,
        )
        entry = struct(
            name = mod_name,
            pcm = iface_pcm,
            src = iface_file,
            embedded = embedded,
            headers = iface_debug_headers,
        )
        known_mod_names[mod_name] = iface_pcm.path
        primary_modules.append(entry)
        direct_modules.append(entry)
        compiled_objs.append(iface_obj)

    # 3. Compile intra-target internal (implementation) partitions (`module M:part;`)
    #    in declaration order. They see deps, implementation_deps, public partitions,
    #    and earlier internal partitions (never primary M per C++20 [module.import]/7),
    #    and are NEVER exposed in CcModuleInfo (visible only to later internal
    #    partitions and this target's srcs).
    internal_partition_modules = []
    if hasattr(ctx.attr, "internal_partitions") and ctx.attr.internal_partitions:
        impl_known_mod_names = dict(known_mod_names)
        for entry in impl_only_modules:
            if entry.name in impl_known_mod_names and impl_known_mod_names[entry.name] != entry.pcm.path:
                fail(
                    "Duplicate C++ module '%s' on %s: conflicting PCMs %s vs %s" % (
                        entry.name,
                        ctx.label,
                        impl_known_mod_names[entry.name],
                        entry.pcm.path,
                    ),
                )
            impl_known_mod_names[entry.name] = entry.pcm.path
        impl_debug_headers = (
            depset() if embedded else depset(
                direct = private_hdrs + ctx.files.additional_compiler_inputs,
                transitive = [impl_comp_ctx.headers],
            )
        )
        for part_target, part_name in ctx.attr.internal_partitions.items():
            _validate_module_name(
                part_name,
                ctx.label,
                require_partition = True,
                expected_primary = expected_primary,
                attr_name = "internal_partitions",
            )
            if part_name in impl_known_mod_names:
                fail(
                    "Duplicate C++ module '%s' on %s: already provided by %s" % (
                        part_name,
                        ctx.label,
                        impl_known_mod_names[part_name],
                    ),
                )
            part_files = part_target.files.to_list()
            if len(part_files) != 1:
                fail("Each entry in internal_partitions must reference exactly one .cppm file, got: %s" % part_files)
            part_src = part_files[0]
            part_pcm = _declare_pcm(ctx, part_name)
            part_obj = _declare_obj(ctx, "intpart", part_src)
            part_dep_mods = _dedupe_modules(
                dep_modules + impl_only_modules + partition_modules + internal_partition_modules,
                ctx.label,
            )
            part_rsp = _write_modmap_rsp(ctx, "intpart_" + part_name, part_dep_mods)
            _compile_interface_unit(
                ctx = ctx,
                cc_toolchain = cc_toolchain,
                feature_configuration = feature_configuration,
                comp_ctx = impl_comp_ctx,
                src_file = part_src,
                module_name = part_name,
                obj_file = part_obj,
                pcm_file = part_pcm,
                module_entries = part_dep_mods,
                modmap_rsp = part_rsp,
                private_hdrs = private_hdrs,
                expanded_copts = expanded_copts,
                expanded_interface_copts = expanded_iface_copts,
                use_pic = use_pic,
                embedded = embedded,
            )
            entry = struct(
                name = part_name,
                pcm = part_pcm,
                src = part_src,
                embedded = embedded,
                headers = impl_debug_headers,
            )
            impl_known_mod_names[part_name] = part_pcm.path
            internal_partition_modules.append(entry)
            compiled_objs.append(part_obj)

    # 4. Compile implementation units (`module M;` .cpp) and/or consumer .cpp/.c sources.
    #    Implementation units receive: deps + implementation_deps + own partitions + own internal_partitions + own primary interface.
    #    All C++ srcs in this target share ONE zero-cost .modmap.rsp file.
    impl_module_entries = _dedupe_modules(
        dep_modules + impl_only_modules + partition_modules + internal_partition_modules + primary_modules,
        ctx.label,
    )
    has_cpp_srcs = any([f.extension != "c" for f in compilable_srcs])
    impl_rsp = _write_modmap_rsp(ctx, "impls", impl_module_entries) if has_cpp_srcs else None

    for src_file in compilable_srcs:
        is_c = src_file.extension == "c"
        src_obj = _declare_obj(ctx, "src", src_file)
        _compile_source_unit(
            ctx = ctx,
            cc_toolchain = cc_toolchain,
            feature_configuration = feature_configuration,
            comp_ctx = impl_comp_ctx,
            src_file = src_file,
            obj_file = src_obj,
            module_entries = impl_module_entries,
            modmap_rsp = impl_rsp,
            private_hdrs = private_hdrs,
            expanded_copts = expanded_copts,
            extra_copts = expanded_impl_copts if not is_c else [],
            use_pic = use_pic,
            is_c = is_c,
        )
        compiled_objs.append(src_obj)

    if use_pic:
        # PIC objects are valid for both PIC and non-PIC static linking on x86-64/ARM64;
        # supplying both avoids double-compiling while supporting opt, --force_pic, fastbuild,
        # dbg, and shared-library consumers uniformly.
        compilation_outputs = cc_common.create_compilation_outputs(
            objects = depset(compiled_objs),
            pic_objects = depset(compiled_objs),
        )
    else:
        compilation_outputs = cc_common.create_compilation_outputs(
            objects = depset(compiled_objs),
        )

    # Public transitive modules NEVER include implementation_deps.
    transitive_modules = depset(
        direct = direct_modules,
        transitive = [dep_modules_depset],
        order = "postorder",
    )
    return compilation_outputs, compiled_objs, direct_modules, transitive_modules

def _collect_runtime_deps(ctx):
    runtimes_tc = ctx.toolchains[_CC_RUNTIMES_TOOLCHAIN]
    if runtimes_tc != None and hasattr(runtimes_tc, "cc_runtimes_info"):
        return list(runtimes_tc.cc_runtimes_info.runtimes)
    return []

def _collect_dynamic_libraries(linking_contexts):
    merged = cc_common.merge_linking_contexts(linking_contexts = linking_contexts)
    seen = {}
    dlls = []
    for linker_input in merged.linker_inputs.to_list():
        for lib in linker_input.libraries:
            # Match rules_cc static-linking behavior: skip dual static+dynamic libraries
            # when linking statically; only collect dynamic-only libraries (e.g. ASan DLL).
            if lib.static_library != None or lib.pic_static_library != None:
                continue
            dyn = lib.dynamic_library
            if dyn != None and dyn.path not in seen:
                seen[dyn.path] = True
                dlls.append(dyn)
    return dlls

def _has_pdb_linkopt(flags):
    for f in flags:
        if f.startswith("-Wl,--pdb="):
            return True
    return False

def _wants_pdb(feature_configuration, ctx, expanded_linkopts, dep_linking_contexts):
    if cc_common.is_enabled(feature_configuration = feature_configuration, feature_name = "generate_pdb_file"):
        return True
    if _has_pdb_linkopt(expanded_linkopts) or _has_pdb_linkopt(ctx.fragments.cpp.linkopts):
        return True
    merged = cc_common.merge_linking_contexts(linking_contexts = dep_linking_contexts)
    for li in merged.linker_inputs.to_list():
        if _has_pdb_linkopt(li.user_link_flags):
            return True
    return False

def _build_runfiles(ctx, direct_files, dep_targets):
    rf = ctx.runfiles(files = direct_files + ctx.files.data)
    merge_list = []
    for dep in dep_targets:
        if DefaultInfo in dep:
            merge_list.append(dep[DefaultInfo].default_runfiles)
    if merge_list:
        rf = rf.merge_all(merge_list)
    return rf

def _cc_module_library_impl(ctx):
    cc_toolchain = find_cc_toolchain(ctx)
    feature_configuration = _configure_features(ctx, cc_toolchain)
    exported_comp_ctx, impl_comp_ctx = _build_compilation_contexts(ctx)

    location_targets = (
        ctx.attr.deps +
        ctx.attr.implementation_deps +
        ctx.attr.additional_compiler_inputs +
        ctx.attr.additional_linker_inputs +
        ctx.attr.data
    )
    expanded_linkopts = _expand_flags(ctx, ctx.attr.linkopts, location_targets)

    compilation_outputs, compiled_objs, direct_modules, transitive_modules = _compile_all_units(
        ctx = ctx,
        cc_toolchain = cc_toolchain,
        feature_configuration = feature_configuration,
        exported_comp_ctx = exported_comp_ctx,
        impl_comp_ctx = impl_comp_ctx,
        location_targets = location_targets,
    )

    dep_linking_contexts = (
        [dep[CcInfo].linking_context for dep in ctx.attr.deps] +
        [dep[CcInfo].linking_context for dep in ctx.attr.implementation_deps]
    )
    if ctx.files.additional_linker_inputs:
        extra_li = cc_common.create_linker_input(
            owner = ctx.label,
            additional_inputs = depset(ctx.files.additional_linker_inputs),
        )
        dep_linking_contexts.append(cc_common.create_linking_context(linker_inputs = depset([extra_li])))

    if compiled_objs:
        own_linking_ctx, linking_outputs = cc_common.create_linking_context_from_compilation_outputs(
            actions = ctx.actions,
            name = ctx.label.name,
            feature_configuration = feature_configuration,
            cc_toolchain = cc_toolchain,
            compilation_outputs = compilation_outputs,
            user_link_flags = expanded_linkopts,
            linking_contexts = dep_linking_contexts,
            alwayslink = ctx.attr.alwayslink,
            disallow_dynamic_library = True,
        )
        archive_files = []
        if linking_outputs.library_to_link != None:
            lib = linking_outputs.library_to_link
            if lib.static_library != None:
                archive_files.append(lib.static_library)
            elif lib.pic_static_library != None:
                archive_files.append(lib.pic_static_library)
    else:
        if expanded_linkopts:
            flag_li = cc_common.create_linker_input(
                owner = ctx.label,
                user_link_flags = expanded_linkopts,
            )
            dep_linking_contexts.append(cc_common.create_linking_context(linker_inputs = depset([flag_li])))
        own_linking_ctx = cc_common.merge_linking_contexts(linking_contexts = dep_linking_contexts)
        archive_files = []

    direct_pcms = [m.pcm for m in direct_modules]
    transitive_pcms = [m.pcm for m in transitive_modules.to_list()]
    runfiles = _build_runfiles(
        ctx,
        direct_files = [],
        dep_targets = ctx.attr.deps + ctx.attr.implementation_deps + ctx.attr.data,
    )

    return [
        DefaultInfo(
            files = depset(archive_files + direct_pcms),
            runfiles = runfiles,
        ),
        CcInfo(
            compilation_context = exported_comp_ctx,
            linking_context = own_linking_ctx,
        ),
        CcModuleInfo(
            direct_modules = direct_modules,
            transitive_modules = transitive_modules,
        ),
        OutputGroupInfo(
            pcm = depset(direct_pcms),
            transitive_pcms = depset(transitive_pcms),
            compilation_outputs = depset(compiled_objs),
        ),
    ]

_COMMON_ATTRS = {
    "_depprune": attr.label(
        default = Label("//bazel/depprune"),
        executable = True,
        cfg = "exec",
    ),
    "_prune_inputs": attr.label(
        default = Label("//bazel:prune_module_inputs"),
        providers = [_PruneInputsInfo],
    ),
    "_prune_headers": attr.label(
        default = Label("//bazel:prune_header_inputs"),
        providers = [_PruneInputsInfo],
    ),
    "additional_compiler_inputs": attr.label_list(
        allow_files = True,
        doc = "Extra input files available to compile/precompile actions and $(location)/$(execpath).",
    ),
    "additional_linker_inputs": attr.label_list(
        allow_files = True,
        doc = "Extra input files available to link actions and $(location)/$(execpath).",
    ),
    "copts": attr.string_list(doc = "Compiler flags applied to both .cppm interfaces and .cpp sources (supports $(location)/$(execpath))."),
    "data": attr.label_list(
        allow_files = True,
        doc = "Runtime data dependencies propagated in runfiles.",
    ),
    "defines": attr.string_list(doc = "Preprocessor defines propagated transitively via CcInfo."),
    "deps": attr.label_list(
        providers = [CcInfo],
        aspects = [_cc_module_propagation_aspect],
        doc = "Public dependencies: accepts cc_module_library and standard cc_library targets (propagates CcModuleInfo through cc_library/alias/label_flag wrappers).",
    ),
    "embed_sources": attr.string(
        default = "auto",
        values = ["auto", "never", "always"],
        doc = "Whether to pass -Xclang -fmodules-embed-all-files ('auto' and 'always' embed sources in BMIs for debug/sandbox parity; 'never' omits embedding while automatically staging unembedded source+header inputs for sandbox soundness).",
    ),
    "hdrs": attr.label_list(
        allow_files = True,
        doc = "Optional public headers (e.g. pure macro companion headers or C interop headers).",
    ),
    "impl_copts": attr.string_list(doc = "Extra compiler flags applied only to .cpp implementation/consumer sources."),
    "implementation_deps": attr.label_list(
        providers = [CcInfo],
        aspects = [_cc_module_propagation_aspect],
        doc = "Private dependencies (headers and/or private module/partition PCMs) visible only to .cpp srcs and linking.",
    ),
    "includes": attr.string_list(doc = "Include directories propagated via CcInfo (mapped to system_includes for external repos)."),
    "interface": attr.label(
        allow_single_file = _INTERFACE_EXTENSIONS,
        doc = "Primary C++20/23 module interface unit (.cppm/.ixx/.ccm).",
    ),
    "interface_copts": attr.string_list(doc = "Extra compiler flags applied only to .cppm interface/partition units."),
    "internal_partitions": attr.label_keyed_string_dict(
        allow_files = _INTERFACE_EXTENSIONS,
        doc = "Optional intra-target internal (non-exported) module implementation partitions (`module Primary:Part;`) mapping {.cppm label: 'Primary:Part'} in topological order. Visible to later internal_partitions and srcs (with access to deps, implementation_deps, and public partitions), and never exposed in CcModuleInfo.",
    ),
    "linkopts": attr.string_list(doc = "Additional linker flags (supports $(location)/$(execpath))."),
    "local_defines": attr.string_list(doc = "Preprocessor defines applied only to this target."),
    "module_name": attr.string(doc = "C++20/23 module name exported by `interface` (e.g. 'loia.core' or 'loia.seq:part')."),
    "partitions": attr.label_keyed_string_dict(
        allow_files = _INTERFACE_EXTENSIONS,
        doc = "Optional intra-target module partitions mapping {.cppm label: 'Primary:Part'} in topological order; Starlark dicts preserve insertion order so later partitions may import earlier ones.",
    ),
    "reduced_bmi": attr.bool(
        default = True,
        doc = "Emit Clang Reduced BMIs (supported in both single-pass and two_phase modes).",
    ),
    "srcs": attr.label_list(
        allow_files = _SRC_EXTENSIONS,
        doc = "Module implementation units (`module M;`), consumer C++/C sources, and/or target-private headers.",
    ),
    "textual_hdrs": attr.label_list(
        allow_files = True,
        doc = "Optional textual headers exposed via CcInfo.",
    ),
    "two_phase": attr.bool(
        default = False,
        doc = "Enable two-phase BMI-first pipelining (CppModulePrecompile -> CppModuleCodegen in parallel with consumers).",
    ),
}

_TOOLCHAINS = use_cc_toolchain() + [
    config_common.toolchain_type(_CC_RUNTIMES_TOOLCHAIN, mandatory = False),
]

cc_module_library = rule(
    implementation = _cc_module_library_impl,
    attrs = dict(
        _COMMON_ATTRS,
        alwayslink = attr.bool(default = False),
    ),
    fragments = ["cpp"],
    toolchains = _TOOLCHAINS,
    provides = [CcInfo, CcModuleInfo],
)

def _cc_module_binary_impl(ctx, is_test = False):
    cc_toolchain = find_cc_toolchain(ctx)
    feature_configuration = _configure_features(ctx, cc_toolchain)
    exported_comp_ctx, impl_comp_ctx = _build_compilation_contexts(ctx)

    location_targets = (
        ctx.attr.deps +
        ctx.attr.implementation_deps +
        ctx.attr.additional_compiler_inputs +
        ctx.attr.additional_linker_inputs +
        ctx.attr.data
    )
    expanded_linkopts = _expand_flags(ctx, ctx.attr.linkopts, location_targets)

    compilation_outputs, compiled_objs, _direct_modules, transitive_modules = _compile_all_units(
        ctx = ctx,
        cc_toolchain = cc_toolchain,
        feature_configuration = feature_configuration,
        exported_comp_ctx = exported_comp_ctx,
        impl_comp_ctx = impl_comp_ctx,
        location_targets = location_targets,
    )

    runtime_deps = _collect_runtime_deps(ctx)
    dep_linking_contexts = (
        [dep[CcInfo].linking_context for dep in ctx.attr.deps] +
        [dep[CcInfo].linking_context for dep in ctx.attr.implementation_deps] +
        [dep[CcInfo].linking_context for dep in runtime_deps]
    )

    pdb_file = None
    additional_outputs = []
    if _wants_pdb(feature_configuration, ctx, expanded_linkopts, dep_linking_contexts):
        pdb_stem = ctx.label.name[:-4] if ctx.label.name.endswith(".exe") else ctx.label.name
        pdb_file = ctx.actions.declare_file(pdb_stem + ".pdb")
        additional_outputs.append(pdb_file)

    linking_outputs = cc_common.link(
        actions = ctx.actions,
        name = ctx.label.name,
        feature_configuration = feature_configuration,
        cc_toolchain = cc_toolchain,
        compilation_outputs = compilation_outputs,
        linking_contexts = dep_linking_contexts,
        user_link_flags = expanded_linkopts,
        additional_inputs = ctx.files.additional_linker_inputs,
        additional_outputs = additional_outputs,
        output_type = "executable",
    )

    executable = linking_outputs.executable

    # Collect runtime dynamic libraries (e.g. ASan DLL or shared-only deps) and stage beside
    # the binary when copy_dynamic_libraries_to_binary is enabled (Windows), matching
    # rules_cc's cc_binary symlink action so mixed packages share identical DLL actions cleanly.
    raw_dlls = _collect_dynamic_libraries(dep_linking_contexts)
    if getattr(linking_outputs, "library_to_link", None) != None:
        dyn = getattr(linking_outputs.library_to_link, "dynamic_library", None)
        if dyn != None and dyn not in raw_dlls:
            raw_dlls.append(dyn)

    copy_dlls = cc_common.is_enabled(
        feature_configuration = feature_configuration,
        feature_name = "copy_dynamic_libraries_to_binary",
    )
    staged_dlls = []
    if copy_dlls and raw_dlls:
        for dll in raw_dlls:
            if dll.dirname != executable.dirname:
                dst = ctx.actions.declare_file(dll.basename, sibling = executable)
                ctx.actions.symlink(
                    output = dst,
                    target_file = dll,
                    progress_message = "Copying Execution Dynamic Library",
                )
                staged_dlls.append(dst)
            else:
                staged_dlls.append(dll)
    else:
        staged_dlls = raw_dlls

    pdb_files = [pdb_file] if pdb_file != None else []

    runfiles = _build_runfiles(
        ctx,
        direct_files = [executable] + staged_dlls,
        dep_targets = ctx.attr.deps + ctx.attr.implementation_deps + runtime_deps + ctx.attr.data,
    )

    # Keep DefaultInfo.files strictly to `[executable]` (matching cc_binary) so
    # $(execpath :bin) and allow_single_file consumers never break under Windows ASan.
    providers = [
        DefaultInfo(
            executable = executable,
            files = depset([executable]),
            runfiles = runfiles,
        ),
        OutputGroupInfo(
            pdb_file = depset(pdb_files),
            runtime_dynamic_libraries = depset(staged_dlls),
            compilation_outputs = depset(compiled_objs),
            transitive_pcms = depset([m.pcm for m in transitive_modules.to_list()]),
        ),
    ]
    if is_test:
        providers.append(
            RunEnvironmentInfo(
                environment = ctx.attr.env,
                inherited_environment = ctx.attr.env_inherit,
            ),
        )
    return providers

def _cc_module_binary_rule_impl(ctx):
    return _cc_module_binary_impl(ctx, is_test = False)

def _cc_module_test_rule_impl(ctx):
    return _cc_module_binary_impl(ctx, is_test = True)

cc_module_binary = rule(
    implementation = _cc_module_binary_rule_impl,
    attrs = _COMMON_ATTRS,
    executable = True,
    fragments = ["cpp"],
    toolchains = _TOOLCHAINS,
)

cc_module_test = rule(
    implementation = _cc_module_test_rule_impl,
    attrs = dict(
        _COMMON_ATTRS,
        env = attr.string_dict(doc = "Environment variables passed when running the test."),
        env_inherit = attr.string_list(doc = "Additional environment variable names inherited from the test runner."),
    ),
    test = True,
    fragments = ["cpp"],
    exec_groups = {
        "test": exec_group(toolchains = [config_common.toolchain_type(_CC_TEST_TOOLCHAIN_TYPE, mandatory = False)]),
    },
    toolchains = _TOOLCHAINS,
)
