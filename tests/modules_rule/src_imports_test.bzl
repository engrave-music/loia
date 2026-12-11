"""Analysis tests for `src_imports`: per-source compile inputs and analysis errors."""

# Empty "test" exec group: the default one needs a test toolchain matching the
# (cross) target platform, which analysis-only tests never use.
_EXEC_GROUPS = {"test": exec_group()}

def _pcm_names(files):
    return sorted([f.basename for f in files if f.extension == "pcm"])

def _rsp_paths(files):
    return [f.path for f in files if f.basename.endswith(".modmap.rsp")]

def _src_inputs_test_impl(ctx):
    expected = ctx.attr.expected_pcms
    seen = {}
    errors = []
    for action in ctx.attr.target_under_test.actions:
        if action.mnemonic != "CppCompile":
            continue
        inputs = action.inputs.to_list()
        srcs = [f.basename for f in inputs if f.extension == "cpp"]
        if len(srcs) != 1 or srcs[0] not in expected:
            continue
        src = srcs[0]
        pcms = _pcm_names(inputs)
        if pcms != sorted(expected[src]):
            errors.append("%s: BMI inputs %s, expected %s" % (src, pcms, sorted(expected[src])))
        rsps = _rsp_paths(inputs)
        if len(rsps) != (1 if pcms else 0):
            errors.append("%s: modmap rsp inputs %s" % (src, rsps))
        seen[src] = (pcms, rsps)

    for src in expected:
        if src not in seen:
            errors.append("%s: no CppCompile action found" % src)

    # Sources with the same closure share one rsp; different closures never do.
    for a in seen:
        for b in seen:
            if a < b and seen[a][0] and seen[b][0]:
                same_closure = seen[a][0] == seen[b][0]
                same_rsp = seen[a][1] == seen[b][1]
                if same_closure != same_rsp:
                    errors.append("%s vs %s: same closure %s but same rsp %s" % (a, b, same_closure, same_rsp))

    return [AnalysisTestResultInfo(success = not errors, message = "\n".join(errors))]

src_inputs_test = rule(
    implementation = _src_inputs_test_impl,
    attrs = {
        "expected_pcms": attr.string_list_dict(doc = "{src basename: exact BMI basenames among its compile inputs}."),
        "target_under_test": attr.label(mandatory = True),
    },
    analysis_test = True,
    exec_groups = _EXEC_GROUPS,
)

def _analysis_failure_test_impl(ctx):
    target = ctx.attr.target_under_test[0]
    if AnalysisFailureInfo not in target:
        return [AnalysisTestResultInfo(success = False, message = "%s analyzed without error" % target.label)]
    messages = [cause.message for cause in target[AnalysisFailureInfo].causes.to_list()]
    for message in messages:
        if ctx.attr.expected_message in message and target.label.name in message:
            return [AnalysisTestResultInfo(success = True, message = "")]
    return [AnalysisTestResultInfo(
        success = False,
        message = "expected an error containing '%s' and '%s', got:\n%s" % (
            ctx.attr.expected_message,
            target.label.name,
            "\n".join(messages),
        ),
    )]

analysis_failure_test = rule(
    implementation = _analysis_failure_test_impl,
    attrs = {
        "expected_message": attr.string(mandatory = True),
        "target_under_test": attr.label(
            mandatory = True,
            cfg = analysis_test_transition(settings = {"//command_line_option:allow_analysis_failures": "True"}),
        ),
    },
    analysis_test = True,
    exec_groups = _EXEC_GROUPS,
)
