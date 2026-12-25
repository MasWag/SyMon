#!/usr/bin/env bats

setup() {
    PROJECT_ROOT="${BATS_TEST_DIRNAME}/.."
    BUILD_DIR="${PROJECT_ROOT}/build"
    EXAMPLE_DIR="${PROJECT_ROOT}/example"
    cmake -S "$PROJECT_ROOT" -B "$BUILD_DIR"
    cmake --build "$BUILD_DIR"
}

extract_example_io() {
    local spec="$1"
    local input="$2"
    local expected="$3"

    awk '/END_INPUT/{f=0}f;/BEGIN_INPUT/{f=1}' "$spec" |
        sed 's/^# *//;' > "$input"
    awk '/END_OUTPUT/{f=0}f;/BEGIN_OUTPUT/{f=1}' "$spec" |
        sed 's/^# *//;' |
        tr -d '[:space:]' > "$expected"
}

assert_example_output() {
    local mode="$1"
    local spec="$2"
    local input
    local expected

    input=$(mktemp)
    expected=$(mktemp)
    extract_example_io "$spec" "$input" "$expected"

    "${BUILD_DIR}/symon" $mode "$spec" -i "$input" |
        tr -d '[:space:]' |
        diff - "$expected"
    rm -f "$input" "$expected"
}

@test "periodic" {
    PERIODIC_DIR="${EXAMPLE_DIR}/periodic"
    size=$("${BUILD_DIR}/symon" -pnf "${PERIODIC_DIR}/periodic.symon" -i "${PERIODIC_DIR}/example.log" | wc -l)
    [ "$size" -eq 9 ]
}

@test "features" {
    readonly SPEC="${EXAMPLE_DIR}/features.symon"
    assert_example_output "-nf" "$SPEC"
}

@test "non-integer boolean" {
    assert_example_output "-bnf" "${EXAMPLE_DIR}/non_integer/boolean.symon"
}

@test "non-integer data-parametric" {
    assert_example_output "-dnf" "${EXAMPLE_DIR}/non_integer/dataparametric.symon"
}

@test "non-integer parametric" {
    assert_example_output "-pnf" "${EXAMPLE_DIR}/non_integer/parametric.symon"
}

@test "expr_assignment" {
    assert_example_output "-bnf" "${EXAMPLE_DIR}/expr_assignment.symon"
}

@test "data parametric unobservable" {
    readonly SPEC="${EXAMPLE_DIR}/unobservable_data_parametric.symon"
    INPUT=$(mktemp)
    awk '/END_INPUT/{f=0}f;/BEGIN_INPUT/{f=1}' "$SPEC" |
        sed 's/^# *//;' > "$INPUT"
    EXPECTED_OUTPUT=$(mktemp)
    awk '/END_OUTPUT/{f=0}f;/BEGIN_OUTPUT/{f=1}' "$SPEC" |
        sed 's/^# *//;' |
        tr -d '[:space:]' > "$EXPECTED_OUTPUT"
    # We ignore the difference in white spaces
    "${BUILD_DIR}/symon" -dnf "$SPEC" -i "$INPUT" |
        tr -d '[:space:]' |
        diff - "$EXPECTED_OUTPUT"
    rm -f "$INPUT" "$EXPECTED_OUTPUT"
}

@test "boolean unobservable" {
    assert_example_output "-bnf" "${EXAMPLE_DIR}/unobservable_boolean.symon"
}

@test "decimal_inputs" {
    assert_example_output "-dnf" "${EXAMPLE_DIR}/decimal_inputs.symon"
}

# Usage: check_number <mode> <expression> <number> [<pattern>]
check_number() {
    SPEC=$(mktemp)
    printf 'var { n: number; }\nsignature a { v: number; }\n%s\n' "$2" > "$SPEC"
    run "${BUILD_DIR}/symon" "$1" -nf "$SPEC" <<< "a $3 1"
    rm -f "$SPEC"
    echo "$1 $2 $3: $output"
    [ "$status" -eq 0 ] || return 1
    if [ $# -eq 3 ]; then
        [ -z "$output" ]
    else
        [[ "$output" == $4 ]]
    fi
}

@test "decimal constants" {
    for mode in -b -d -p; do
        check_number $mode 'a(v | v > 1.5)' 1.5
        check_number $mode 'a(v | v > 1.5)' 1.51 '@1*'
        check_number $mode 'a(v | -1.25 >= v)' -1.25 '@1*'
        check_number $mode 'a(v | -1.25 >= v)' -1.2
        check_number $mode 'a(v | v = 0.1)' 0.1 '@1*'
        check_number $mode 'a(v | v + 0.5 < 2.25 - 0.25)' 1.4 '@1*'
        check_number $mode 'a(v | v + 0.5 < 2.25 - 0.25)' 1.5
        check_number $mode 'a(v | 1 = 1 | n := 0.25; n := n + 1.5)' 1 '@1*'
    done
    check_number -b 'a(v | | n := v + 1.5)' 1 '*x0 == 2.5*'
    check_number -d 'a(v | | n := v + 1.5)' 1 '*2\*A = 5*'
    check_number -p 'a(v | | n := v + 1.5)' 1 '*2\*A = 5*'
    # The constants are exact in the data-parametric and parametric modes
    for mode in -d -p; do
        check_number $mode 'a(v | v + 0.2 = 0.3)' 0.1 '@1*'
        check_number $mode 'a(v | v = 0.1)' 0.10000000000000000001
    done
}

@test "parentheses in numeric expressions" {
    for mode in -b -d -p; do
        check_number $mode 'a(v | v > (1 + 1))' 2
        check_number $mode 'a(v | v > (1 + 1))' 3 '@1*'
        check_number $mode 'a(v | 5 - (v - (1 + 0.5)) = 2.5)' 4 '@1*'
        check_number $mode 'a(v | 5 - (v - (1 + 0.5)) = 2.5)' 1
        check_number $mode 'a(v | | n := (v - (2 - 1)) + (3))' 1 '*3*'
    done
}

@test "unsupported numeric constraints are reported" {
    for mode in -d -p; do
        run check_number $mode 'a(v | v <> 1)' 2
        [ "$status" -eq 1 ]
        [[ "$output" == *"Unsupported numeric constraint or update in this mode: v <> 1"* ]]
    done
}

@test "any is the disjunction of all the signatures" {
    DIR=$(mktemp -d)
    HEADER='signature a { s: string; } signature b { n: number; } signature c { }'
    printf 'a\tfoo\t1\nb\t3\t2\nc\t4\na\tbar\t4\nb\t2\t7\n' > "$DIR/word"
    printf '%s\nany*; within (<= 3) { any; b(n) }\n' "$HEADER" > "$DIR/any.symon"
    printf '%s\nexpr all { a(s) || b(n) || c() }\nall*; within (<= 3) { all; b(n) }\n' "$HEADER" > "$DIR/all.symon"
    for mode in -b -d -p; do
        "${BUILD_DIR}/symon" $mode -nf "$DIR/any.symon" -i "$DIR/word" > "$DIR/any.out"
        "${BUILD_DIR}/symon" $mode -nf "$DIR/all.symon" -i "$DIR/word" > "$DIR/all.out"
        [ "$(grep -o '@' "$DIR/any.out" | wc -l)" -eq 2 ]
        diff "$DIR/any.out" "$DIR/all.out"
    done
    rm -rf "$DIR"
}

@test "any does not match unobservable transitions" {
    # One of the action IDs is reserved for unobservable transitions
    DIR=$(mktemp -d)
    for size in 127 128 129; do
        for i in $(seq 0 $((size - 1))); do
            echo "signature ev$i { }"
        done > "$DIR/signatures"
        (cat "$DIR/signatures"; echo 'any') > "$DIR/any.symon"
        (cat "$DIR/signatures"; echo 'any*; ev0()') > "$DIR/star.symon"
        for mode in -b -d -p; do
            [ -z "$("${BUILD_DIR}/symon" $mode -nf "$DIR/any.symon" < /dev/null)" ]
            [ "$("${BUILD_DIR}/symon" $mode -nf "$DIR/any.symon" <<< "ev$((size - 1)) 1" | grep -o '@' | wc -l)" -eq 1 ]
            [ "$("${BUILD_DIR}/symon" $mode -nf "$DIR/star.symon" <<< $'ev127 1\nev0 2' 2> /dev/null | grep -o '@' | wc -l)" -eq 1 ]
        done
    done
    rm -rf "$DIR"
}

@test "malformed timed word" {
    SPEC="${EXAMPLE_DIR}/copy/copy.symon"
    run "${BUILD_DIR}/symon" -nf "$SPEC" <<< $'update x 100 1\nupdate y 2'
    [ "$status" -eq 1 ]
    [[ "$output" == *"Error: stdin: line 2: event update must have"* ]]
}

@test "tiny timestamp" {
    run "${BUILD_DIR}/symon" -pnf "${EXAMPLE_DIR}/non_integer/parametric.symon" <<< $'ping 12 0\nping 12 1e-309'
    [ "$status" -eq 0 ]
}

@test "no matches after a malformed line" {
    # With an unobservable transition, there is a match after the last event
    SPEC="${EXAMPLE_DIR}/unobservable_boolean.symon"
    for mode in -b -d -p; do
        run "${BUILD_DIR}/symon" $mode -nf "$SPEC" <<< $'ping 5 1\nping 5 3'
        [ "$status" -eq 0 ]
        [[ "$output" == *"@"* ]]
        run "${BUILD_DIR}/symon" $mode -nf "$SPEC" <<< $'ping 5 1\nping 5 3\nping bad 4'
        [ "$status" -eq 1 ]
        [ "$output" = "Error: stdin: line 3: invalid number bad" ]
    done
}

@test "read error" {
    run "${BUILD_DIR}/symon" -nf "${EXAMPLE_DIR}/copy/copy.symon" < "${EXAMPLE_DIR}"
    [ "$status" -eq 1 ]
    [ "$output" = "Error: stdin: line 1: failed to read the timed word" ]
}

# Usage: check_matches <mode> <expression> <timed word> [<pattern>]
# Check that an output line matches the pattern, or that there are no matches if the pattern is omitted
check_matches() {
    SPEC=$(mktemp)
    printf 'var { x: string; n: number; p: param; q: param; }\nsignature a { s: string; }\nsignature b { s: string; }\n%s\n' "$2" > "$SPEC"
    run "${BUILD_DIR}/symon" "$1" -nf "$SPEC" <<< "$3"
    rm -f "$SPEC"
    echo "$1 $2: $output"
    [ "$status" -eq 0 ] || return 1
    if [ $# -eq 3 ]; then
        [ -z "$output" ]
    else
        [[ "$output" == $4 ]]
    fi
}

# Usage: check_init <mode> <init> <expression> <timed word> [<pattern>]
check_init() {
    SPEC=$(mktemp)
    printf 'var { x: string; n: number; }\n%s\nsignature a { s: string; v: number; }\n%s\n' "$2" "$3" > "$SPEC"
    run "${BUILD_DIR}/symon" "$1" -nf "$SPEC" <<< "$4"
    rm -f "$SPEC"
    echo "$1 $2 $3: $output"
    [ "$status" -eq 0 ] || return 1
    if [ $# -eq 4 ]; then
        [ -z "$output" ]
    else
        [[ "$output" == $5 ]]
    fi
}

@test "init" {
    for mode in -b -d -p; do
        check_init $mode 'init { n = 5 }' 'a(s, v | v = n)' 'a u 5 1' '*time-point 0*'
        check_init $mode 'init { n = 5 }' 'a(s, v | v = n)' 'a u 0 1'
        check_init $mode 'init { x == "u" && n = 1 }' 'a(s, v | s == x && v > n)' 'a u 2 1' '*x0 == u*'
        check_init $mode 'init { x == "" }' 'a(s, v | s == x)' 'a u 2 1'
        check_init $mode 'init { n = 2 }' 'a(s, v | | n := n + v); a(s, v | n = v)' $'a u 3 1\na u 5 2' '*time-point 1*'
        check_init $mode 'init { n = 2 }' 'within (<= 3) { a(s, v | v > n) }' 'a u 3 2' '*time-point 0*'
        # The empty word is not reported
        check_init $mode 'init { n = 2 }' 'a(s, v)*' 'a u 3 1' '*'
        [ "$(grep -c '@' <<< "$output")" -eq 1 ]
    done
    for mode in -b -d -p; do
        check_init $mode 'init { n = 1.5 }' 'a(s, v | v > n)' 'a u 1.75 1' '*time-point 0*'
        check_init $mode 'init { n = 1.5 }' 'a(s, v | v > n)' 'a u 1.5 1'
        check_init $mode 'init { n = (4 - (1 + 2)) }' 'a(s, v | v = n)' 'a u 1 1' '*time-point 0*'
    done
    for mode in -d -p; do
        check_init $mode 'init { n > 0 && x != "u" }' 'a(s, v | v > n && s == x)' 'a v 3 1' '*x0 == v*'
        check_init $mode 'init { n > 0 && x != "u" }' 'a(s, v | v > n && s == x)' $'a v 0 1\na u 3 2'
    done
}

@test "init in the Boolean mode needs concrete values" {
    run check_init -b 'init { n > 0 }' 'a(s, v)' 'a u 1 1'
    [ "$status" -eq 1 ]
    [[ "$output" == *"In the Boolean mode, init must give each variable at most one constant value"* ]]
}

@test "default initial values" {
    # Numbers are zero in the Boolean mode
    check_init -b '' 'a(s, v | n = 0 | n := n + v)' 'a u 3 1' '*x0 == 3*'
    # Strings are empty in the Boolean mode
    check_init -b '' 'a(s, v | s == x)' 'a u 1 1'
    check_init -b '' 'a(s, v | s != x)' 'a u 1 1' '*time-point 0*'
    check_init -b '' 'a(s, v | x == "")' 'a u 1 1' '*time-point 0*'
    # They are unknown in the other modes
    for mode in -d -p; do
        check_init $mode '' 'a(s, v | s == x); a(s, v | s == x)' $'a u 1 1\na u 1 2' '*x0 == u*'
        check_init $mode '' 'a(s, v | s == x); a(s, v | s == x)' $'a u 1 1\na v 1 2'
    done
    check_init -d '' 'a(s, v | n > v)' 'a u 3 1' '*A > 3*'
    check_init -p '' 'a(s, v | n > v)' 'a u 3 1' '*A > 3*'
}

# Usage: check_strings <mode> <init> <expression> [<pattern>]
check_strings() {
    SPEC=$(mktemp)
    printf 'var { x: string; y: string; z: string; }\n%s\nsignature a { s: string; }\n%s\n' "$2" "$3" > "$SPEC"
    run "${BUILD_DIR}/symon" "$1" -nf "$SPEC" <<< 'a u 1'
    rm -f "$SPEC"
    echo "$1 $2 $3: $output"
    [ "$status" -eq 0 ] || return 1
    if [ $# -eq 3 ]; then
        [ -z "$output" ]
    else
        [[ "$output" == $4 ]]
    fi
}

@test "special characters in string literals" {
    for mode in -b -d -p; do
        for literal in "O'Brien" "'" "'a' == 'b'" "x0" ' a,  b} ' '\n' 'あ' ''; do
            SPEC=$(mktemp)
            printf '%s\n' 'var { x: string; y: string; }' "init { x == \"$literal\" }" 'signature a { s: string; }' \
                "a(s | s == \"$literal\" && s == x && \"$literal!\" != s | y := \"$literal\"); a(s | s == y)" > "$SPEC"
            JSON="\"${literal//\\/\\\\}\""
            EVENT="{\"event\": \"a\", \"s\": $JSON, \"time\": 1}"
            run "${BUILD_DIR}/symon" $mode -nf "$SPEC" --input-format jsonl --output-format jsonl <<< "$EVENT"$'\n'"$EVENT"
            rm -f "$SPEC"
            echo "$mode <$literal>: $output"
            [ "$status" -eq 0 ]
            [[ "$output" == *"\"x\": $JSON, \"y\": $JSON"* ]]
        done
    done
}

@test "assignment of a number to a string" {
    for mode in -b -d -p; do
        for value in 5 '(y)' '1 + 2'; do
            run check_strings $mode '' "a(s | | x := $value)"
            [ "$status" -eq 1 ]
            [[ "$output" == *"Expected a string variable or a string literal but got: $value"* ]]
        done
    done
}

@test "string constraints do not depend on their order" {
    for mode in -d -p; do
        for init in 'x == y && y == "u"' 'y == "u" && x == y' 'x == y && y == z && "u" == z'; do
            check_strings $mode "init { $init }" 'a(s | s == x)' '*x0 == u*x1 == u*'
            check_strings $mode "init { $init }" 'a(s | s != x)'
        done
        check_strings $mode 'init { x != y && y == "u" }' 'a(s | s == x)'
        check_strings $mode '' 'a(s | x == y && y == s)' '*x0 == u*x1 == u*'
        check_strings $mode '' 'a(s | x == y && y == s && x == "v")'
    done
}

@test "comparison of unknown strings is reported" {
    for mode in -d -p; do
        for init in 'x == y' 'x != y' 'x == y && z == "u"'; do
            run check_strings $mode "init { $init }" 'a(s)'
            [ "$status" -eq 1 ]
            [[ "$output" == *"Unsupported init: it compares two strings but gives a value to neither of them"* ]]
        done
        for expression in 'a(s | x == y)' 'a(s); unobservable( | x == y)' 'unobservable( | x != y); a(s)'; do
            run check_strings $mode '' "$expression"
            [ "$status" -eq 1 ]
            [[ "$output" == *"Comparison of two unknown strings is not supported"* ]]
        done
        # The other constraints are not satisfied
        check_strings $mode '' 'a(s | x == y && s == "v")'
    done
}

@test "withdraw" {
    for mode in -b -d -p; do
        run "${BUILD_DIR}/symon" $mode -nf "${EXAMPLE_DIR}/withdraw/withdraw.symon" -i "${EXAMPLE_DIR}/withdraw/withdraw.txt"
        [ "$status" -eq 0 ]
        [ -n "$output" ]
    done
}

@test "frequent" {
    for mode in -b -d -p; do
        run "${BUILD_DIR}/symon" $mode -nf "${EXAMPLE_DIR}/exim4/frequent/frequent.symon" -i "${EXAMPLE_DIR}/exim4/frequent/example.log"
        [ "$status" -eq 0 ]
        [ "${#lines[@]}" -eq 1 ]
        [[ "$output" == *"(time-point 18)"*"x0 == alice@example.com"*"11"* ]]
    done
}

@test "conjunction" {
    WORD=$'a u 1\nb v 2.5'
    for mode in -b -d -p; do
        check_matches $mode 'a(s) && a(s)' "$WORD" '*time-point 0*'
        check_matches $mode 'all_of { a(s) } and { a(s | | x := s) } and { a(s | s != "v") }; b(s)' "$WORD" '*time-point 1*x0 == u*'
        check_matches $mode 'within (<= 3) { a(s); b(s) } && within (>= 2) { a(s); b(s) }' "$WORD" '*time-point 1*'
        check_matches $mode 'within (<= 3) { a(s); b(s) } && within (> 2.5) { a(s); b(s) }' "$WORD"
        check_matches $mode 'a(s) && b(s)' "$WORD"
    done
    for mode in -d -p; do
        check_matches $mode 'all_of { a(s) } and { a(s | s == x) }; b(s)' "$WORD" '*time-point 1*x0 == u*'
    done
}

@test "conjunction with timing parameters" {
    WORD=$'a u 1\nb v 3'
    # The timing parameters p and q are A and B, respectively
    check_matches -p 'within (<= p) { a(s); b(s) } && within (= q) { a(s); b(s) }' "$WORD" '*B = 3, A >= 3*'
    check_matches -p '(a(s); within (= p) { b(s) }) && (within (= q) { a(s) }; b(s))' "$WORD" '*B = 1, A = 2*'
}

@test "conjunction with unobservable transitions" {
    WORD=$'a u 1\nb v 3'
    WAIT='within (= 1) { unobservable( | | x := x) }'
    for mode in -b -d -p; do
        # Only one of the expressions has an unobservable transition
        check_matches $mode "(unobservable( | 1 = 1); a(s)) && a(s)" "$WORD" '*time-point 0*'
        check_matches $mode "a(s) && (unobservable( | 1 = 1); a(s))" "$WORD" '*time-point 0*'
        check_matches $mode "(a(s); $WAIT; b(s)) && (a(s); b(s))" "$WORD" '*time-point 1*'
        # Both expressions have unobservable transitions at different times
        check_matches $mode "($WAIT; $WAIT; a(s)) && a(s)" "$WORD"
        check_matches $mode "(a(s); $WAIT; $WAIT; b(s)) && (a(s); $WAIT; b(s))" "$WORD" '*time-point 1*'
        # One of the expressions can finish earlier
        check_matches $mode "(a(s); $WAIT) && a(s)" "$WORD" '*time-point 1*'
        check_matches $mode "a(s) && (a(s); $WAIT)" "$WORD" '*time-point 1*'
        check_matches $mode "(a(s); $WAIT; $WAIT) && (a(s); $WAIT)" "$WORD" '*time-point 1*'
        check_matches $mode "(a(s); $WAIT) && (a(s); $WAIT)" "$WORD" '*time-point 1*'
        [ "$(grep -c '@' <<< "$output")" -eq 1 ]
        # The conjunction can continue after one of them passes a final state
        check_matches $mode "((a(s); ($WAIT)?) && a(s)); b(s)" "$WORD" '*time-point 1*'
    done
}

@test "conjunction of expressions finishing at different times" {
    U='unobservable( | 1 = 1)'
    for mode in -b -d -p; do
        for expr in "within (= 2) { a(s); $U } && a(s)" "a(s) && within (= 2) { a(s); $U }" \
            "all_of { a(s) } and { within (= 2) { a(s); $U } } and { a(s) }" "within (= 2) { (a(s); $U) && (a(s); $U) }"; do
            check_matches $mode "$expr" 'a u 1' '@*'
            check_matches $mode "$expr" 'a u 2' '@*'
            check_matches $mode "$expr" 'a u 3'
        done
    done
    # The match is at the later time
    for mode in -b -d; do
        check_matches $mode "within (= 2) { a(s); $U } && a(s)" 'a u 1' '@2.0*'
        check_matches $mode "within (= 2) { a(s); $U } && within (= 3) { a(s); $U }" 'a u 1' '@3.0*'
        [ "$(grep -c '@' <<< "$output")" -eq 1 ]
    done
    # The timing parameter p is A
    check_matches -p "within (= p) { a(s); $U } && within (<= 3) { a(s) }" 'a u 2' '*A >= 2*'
}

@test "unobservable transitions with inequalities" {
    U='unobservable( | 1 = 1)'
    CONJ="(within (= 1) { $U }; a(s)) && a(s)"
    for mode in -b -d -p; do
        check_matches $mode "within (<= 3) { $CONJ }" 'a u 2' '*time-point 0*'
        check_matches $mode "within (<= 3) { $CONJ }" 'a u 4'
        check_matches $mode "within (> 1) { $CONJ }" 'a u 2' '*time-point 0*'
    done
    # The time of an unobservable transition is not unique
    SPEC=$(mktemp)
    printf 'signature a { }\nwithin (>= 2) { a(); %s }\n' "$U" > "$SPEC"
    for mode in -b -d; do
        run "${BUILD_DIR}/symon" $mode -nf "$SPEC" <<< 'a 1'
        [ "$status" -eq 1 ]
        [ "$output" = "Error: $SPEC: an unobservable transition with > or >= in within but without = is supported only in the parametric mode" ]
    done
    run "${BUILD_DIR}/symon" -pnf "$SPEC" <<< 'a 1'
    [ "$status" -eq 0 ]
    [[ "$output" == *"@"* ]]
    rm -f "$SPEC"
}

@test "conjunction executes the left and right updates in this order" {
    EXPR='(a(s | | n := 0); b(s | | n := n + 1)) && (a(s); b(s | | n := n + 2))'
    check_matches -b "$EXPR" $'a u 1\nb v 3' '*x0 == 3*'
    check_matches -d "$EXPR" $'a u 1\nb v 3' '*A = 3*'
    check_matches -p "$EXPR" $'a u 1\nb v 3' '*Num: A = 3*'
    # The assignment of the right expression is executed last
    check_matches -b 'a(s | | n := 5) && a(s | | n := 7)' 'a u 1' '*x0 == 7*'
}

@test "unobservable transitions do not go back to the past" {
    for mode in -b -d -p; do
        check_matches $mode 'a(s); within (= 2) { b(s); unobservable( | | x := x) }' $'a u 1\nb v 4'
        check_matches $mode 'a(s); within (= 2) { b(s); unobservable( | | x := x) }' $'a u 1\nb v 2' '*time-point 2*'
    done
}

@test "unknown events" {
    SPEC="${EXAMPLE_DIR}/copy/copy.symon"
    run "${BUILD_DIR}/symon" -nf "$SPEC" <<< $'foo 1'
    [ "$status" -eq 0 ]
    [ "$output" = "Undefined action: foo" ]
    run "${BUILD_DIR}/symon" -nf "$SPEC" --unknown-events error <<< $'foo 1'
    [ "$status" -eq 1 ]
    [[ "$output" == *"line 1: undefined event foo"* ]]
}

@test "each match is in one line" {
    # A specification with two matches at different events
    SPEC=$(mktemp)
    printf 'var { saved: number; }\nsignature a { n: number; }\na(n | | saved := n)+\n' > "$SPEC"
    "${BUILD_DIR}/symon" -nf "$SPEC" <<< $'a 1 1\na 2 2' > "$SPEC.out"
    [ "$(grep -c '^@' "$SPEC.out")" -eq 2 ]
    [ "$(wc -l < "$SPEC.out")" -eq 2 ]
    rm -f "$SPEC" "$SPEC.out"
}

@test "JSON Lines" {
    DIR=$(mktemp -d)
    # In the timed word, the value is after the id, whereas the order is different in JSON
    printf 'var { who: string; limit: number; }\nsignature update { id: string; value: number; }\nupdate(i, v | | who := i; limit := v); within (< 3) { update(i, v | i == who && v > limit) }\n' > "$DIR/spec.symon"
    printf 'update x 100 1\nupdate x 200.5 2.5\nupdate y 150 8\n' > "$DIR/word"
    printf '%s\n' '{"time": 1, "value": 100, "id": "x", "event": "update", "other": [{"id": 1}]}' \
        '{"time": 2.5, "value": 200.5, "id": "x", "event": "update"}' \
        '{"time": 8, "value": 150, "id": "y", "event": "update"}' > "$DIR/word.jsonl"
    for mode in -b -d -p; do
        "${BUILD_DIR}/symon" $mode -nf "$DIR/spec.symon" -i "$DIR/word" > "$DIR/text"
        "${BUILD_DIR}/symon" $mode -nf "$DIR/spec.symon" -i "$DIR/word.jsonl" --input-format jsonl > "$DIR/jsonl"
        [ -s "$DIR/text" ]
        diff "$DIR/text" "$DIR/jsonl"
        run "${BUILD_DIR}/symon" $mode -nf "$DIR/spec.symon" -i "$DIR/word.jsonl" --input-format jsonl --output-format jsonl
        [ "$status" -eq 0 ]
        [ "$output" = '{"time": 2.5, "index": 1, "values": {"who": "x", "limit": 100}, "constraints": []}' ]
    done
    rm -rf "$DIR"
}

@test "JSON Lines: no matches after a malformed line" {
    WORD=$'{"event": "ping", "n": 5, "time": 1}\n{"event": "ping", "n": 5, "time": 3}'
    for mode in -b -d -p; do
        SYMON=("${BUILD_DIR}/symon" $mode -nf "${EXAMPLE_DIR}/unobservable_boolean.symon" --input-format jsonl --output-format jsonl)
        run "${SYMON[@]}" <<< "$WORD"
        [ "$status" -eq 0 ]
        [[ "$output" == *'"index": 2'* ]]
        run "${SYMON[@]}" <<< "$WORD"$'\n{"event": "ping"}'
        [ "$status" -eq 1 ]
        [ "$output" = "Error: stdin: line 3: missing field n" ]
    done
}

@test "JSON Lines: non-finite numbers" {
    run "${BUILD_DIR}/symon" -bnf "${EXAMPLE_DIR}/decimal_inputs.symon" --output-format jsonl <<< $'ping 1e308 1\nping 1e308 2'
    [ "$status" -eq 0 ]
    [[ "$output" == *'"total": "inf"'* ]]
}

@test "JSON Lines: no matches with an invalid specification" {
    DIR=$(mktemp -d)
    # The unobservable transition makes a match without any events
    EXPR='within (= 2) { unobservable( | | z := z) }'
    printf 'var { z: number; }\nsignature a { time: number; }\n%s\n' "$EXPR" > "$DIR/reserved.symon"
    printf 'var { z: number; }\nsignature a { n: number; n: number; }\n%s\n' "$EXPR" > "$DIR/fields.symon"
    printf 'var { z: number; z: param; }\nsignature a { n: number; }\n%s\n' "$EXPR" > "$DIR/variables.symon"
    printf 'var { z: number; }\nsignature a { n: number; }\n%s\n' "$EXPR" > "$DIR/valid.symon"
    for mode in -b -d -p; do
        [ -n "$("${BUILD_DIR}/symon" $mode -nf "$DIR/valid.symon" --input-format jsonl --output-format jsonl < /dev/null)" ]
        for name in reserved fields; do
            run "${BUILD_DIR}/symon" $mode -nf "$DIR/$name.symon" --input-format jsonl --output-format jsonl < /dev/null
            [ "$status" -eq 1 ]
            [[ "$output" == "Error: "* ]]
            [[ "$output" != *'"index"'* ]]
        done
        run "${BUILD_DIR}/symon" $mode -nf "$DIR/valid.symon" -i "$DIR/missing"
        [ "$status" -eq 1 ]
        [[ "$output" != *"@"* ]]
    done
    run "${BUILD_DIR}/symon" -pnf "$DIR/variables.symon" --output-format jsonl < /dev/null
    [ "$status" -eq 1 ]
    [ "$output" = "Error: $DIR/variables.symon: the variable name z is declared more than once" ]
    rm -rf "$DIR"
}

@test "strings with special characters in mixed formats" {
    SPEC=$(mktemp)
    printf 'var { s: string; }\nsignature a { m: string; }\na(m | | s := m)\n' > "$SPEC"
    for mode in -b -d -p; do
        run "${BUILD_DIR}/symon" $mode -nf "$SPEC" --input-format jsonl <<< '{"event": "a", "m": "x\ny\u0000z", "time": 1}'
        [ "$status" -eq 0 ]
        [ "${#lines[@]}" -eq 1 ]
        [[ "$output" == *'x0 == x\ny\x00z'* ]]
        run "${BUILD_DIR}/symon" $mode -nf "$SPEC" --output-format jsonl <<< $'a x\xffy 1'
        [ "$status" -eq 0 ]
        [[ "$output" == *$'"s": "x\xef\xbf\xbdy"'* ]]
    done
    rm -f "$SPEC"
}

@test "JSON Lines requires the new syntax" {
    run "${BUILD_DIR}/symon" -f spec -s signature --output-format jsonl
    [ "$status" -eq 1 ]
    [[ "$output" == *"jsonl is available only with --new"* ]]
}

@test "version" {
    run "${BUILD_DIR}/symon" -V
    [ "$status" -eq 0 ]
    [ "${lines[0]}" = "SyMon 0.0.2" ]
}
