"""The turn windows of the game's C: where each opens and closes, its shape
and marks, the summary of them, and the check of a guarded window's kernel
call and of each kernel call's window."""

import subprocess
import sys

import windows
from support import ROOT, TreeTest, run

# a source with a window of each kind: one run of statements, spread,
# calling, branching, opened by matrix_push_unit, reloading the unit
# matrix, a stray unit load, a window no pop closes, and the same window on
# a guard's non-matching side, which SHC never reads. nested's windows push
# the unit matrix by njPushMatrix, and push again inside: by njPushMatrix
# of another matrix, popped alone, and by njPushMatrixEx, popped with the
# window by njPopMatrix(2)
SOURCE = """\
void run(Rotation *ang, NJS_VECTOR *v)
{
    njPushMatrixEx();
    njUnitMatrix(NULL);
    njRotateZ(NULL, ang->z);
    njRotateX(NULL, ang->x);
    njRotateY(NULL, -ang->y);
    njCalcVector(NULL, v, v);
    njPopMatrixEx();
}

void spread(NJS_VECTOR *v)
{
    njPushMatrix(NULL);
    njUnitMatrix(NULL);
    njRotateY(NULL, 0x4000);
    v->x = 1.0F;
    njCalcVector(NULL, v, v);
    njPopMatrix(1);
}

void drawn(NJS_POINT3 *pos, Angle y, NJS_POINT3 *at)
{
    matrix_push_unit();
    njTranslateV(NULL, pos);
    njRotateY(NULL, y);
    if (at != NULL) {
        njCalcPoint(NULL, at, at);
    }
    njCnkDrawObject(object(y));
    njPopMatrixEx();
}

void twice(NJS_VECTOR *v)
{
    njPushMatrixEx();
    njUnitMatrix(NULL);
    njRotateX(NULL, 1);
    njCalcVector(NULL, v, v);
    njUnitMatrix(NULL);
    njScale(NULL, 2.0F, 2.0F, 2.0F);
    njCalcVector(NULL, v, v);
    njPopMatrixEx();
    njUnitMatrix(NULL);
}

void open(void)
{
    njPushMatrixEx();
    njUnitMatrix(0);
#ifdef NONMATCHING
    njPushMatrixEx();
    njUnitMatrix(NULL);
    njPopMatrixEx();
#endif
}

void nested(NJS_POINT3 *p, NJS_MATRIX *m)
{
    njPushMatrix(&_nj_unit_matrix_);
    njRotateY(NULL, 0x4000);
    njPushMatrix(m);
    njCalcPoint(NULL, p, p);
    njPopMatrix(1);
    njCalcPoint(NULL, p, p);
    njPopMatrix(1);
    njPushMatrix(&_nj_unit_matrix_);
    njPushMatrixEx();
    njRotateZ(NULL, 1);
    njCalcVector(NULL, p, p);
    njPopMatrix(2);
}
"""

# a window that a guard replaces by its kernel's call, which takes the
# window's angles and vectors
GUARDED = """\
void turn(struct task_work *work, NJS_VECTOR *v, NJS_POINT3 *p)
{
#ifdef NONMATCHING
    /* keeps the shipped bits */
    zam_vec3_turn_yxz(work->ang.x, -work->ang.y, work->ang.z, &v->x, &p->x);
#else
    matrix_push_unit();
    njRotateZ(NULL, work->ang.z);
    njRotateX(NULL, work->ang.x);
    njRotateY(NULL, -work->ang.y);
    njCalcVector(NULL, v, p);
    njPopMatrixEx();
#endif
}
"""

# a window of one turn, which a guard replaces by its kernel's call
TURN = """\
void turn(Angle a, NJS_VECTOR *v, NJS_VECTOR *w)
{
#ifdef NONMATCHING
    zam_vec3_turn_x(a, &v->x, &w->x);
#else
    matrix_push_unit();
    njRotateX(NULL, a);
    njCalcVector(NULL, v, w);
    njPopMatrixEx();
#endif
}
"""
# a window that moves to a point an accessor macro reads, and its kernel's call
ACCESSOR = '#define OWN(task) ((struct own *)(task)->motion.p)\n'
PLACED = """\
void place(struct task *task, struct task_work *work, NJS_POINT3 *p)
{
#ifdef NONMATCHING
    zam_vec3_place_y(&{track}(task)->pivot.x, work->ang.y, &p->x, &work->pos.x);
#else
    njPushMatrixEx();
    njUnitMatrix(NULL);
    njTranslateEx(&{track}(task)->pivot);
    njRotateY(NULL, work->ang.y);
    njCalcPoint(NULL, p, &work->pos);
    njPopMatrixEx();
#endif
}
"""
# TURN's guard written the other way round: the matching side first
INVERSE = TURN.replace('#ifdef NONMATCHING\n    zam_vec3_turn_x(a, &v->x, &w->x);\n#else\n', '#ifndef NONMATCHING\n').replace(
    '#endif', '#else\n    zam_vec3_turn_x(a, &v->x, &w->x);\n#endif')


def problems(text):
    """--check's lines for text's guarded windows."""
    return [line for window in windows.windows('a.c', text) if 'guarded' in window.marks
            for line in windows.problems(window)]


def checked(text):
    """--check's lines for text: its guarded windows', then its kernel calls'."""
    found = windows.windows('a.c', text)
    return [line for window in found if 'guarded' in window.marks
            for line in windows.problems(window)] + windows.strays('a.c', text, found)


class Windows(TreeTest):
    def found(self, text):
        return {window.function: window for window in windows.windows('a.c', text)}

    def test_classes_each_window_by_its_steps_and_marks(self):
        found = windows.windows('a.c', SOURCE)
        self.assertEqual([(window.function, window.line, window.opener, window.shape, sorted(window.marks),
                           window.closed) for window in found], [
            ('run', 3, 'njPushMatrixEx()', 'Z X Y vector', [], True),
            ('spread', 14, 'njPushMatrix(NULL)', 'Y vector', ['spread'], True),
            ('drawn', 24, 'matrix_push_unit()', 'T Y point', ['branches', 'calls', 'spread'], True),
            ('twice', 36, 'njPushMatrixEx()', 'X vector U S vector', [], True),
            ('twice', 44, 'njUnitMatrix(NULL)', '', [], False),
            ('open', 49, 'njPushMatrixEx()', '', [], False),
            ('nested', 60, 'njPushMatrix(&_nj_unit_matrix_)', 'Y point point', ['calls'], True),
            ('nested', 67, 'njPushMatrix(&_nj_unit_matrix_)', 'Z vector', ['calls'], True)])

    def test_counts_each_push_and_pop_toward_the_depth(self):
        # the push of another matrix and its pop lie inside the first window, and the second closes with the pop
        # of two levels
        first, second = (window for window in windows.windows('a.c', SOURCE) if window.function == 'nested')
        self.assertEqual([str(call) for _, call in first.steps], [
            'njRotateY(NULL, 0x4000)', 'njPushMatrix(m)', 'njCalcPoint(NULL, p, p)', 'njPopMatrix(1)',
            'njCalcPoint(NULL, p, p)'])
        self.assertEqual([str(call) for _, call in second.steps], [
            'njPushMatrixEx()', 'njRotateZ(NULL, 1)', 'njCalcVector(NULL, p, p)'])

    def test_keeps_each_guards_two_sides_by_the_lines_of_its_matching_side(self):
        text = '#ifdef NONMATCHING\na();\n#else\nb();\nc();\n#endif\n#ifdef NONMATCHING\n#else\nd();\n#endif\n'
        self.assertEqual(windows.matching_side(text)[1], {4: (0, 'a();', 'b();\nc();'), 5: (0, 'a();', 'b();\nc();'),
                                                          9: (1, '', 'd();')})

    def test_names_the_kernel_of_a_shape_that_takes_one(self):
        found = self.found(SOURCE)
        self.assertEqual(found['run'].kernel, 'zam_vec3_turn_yxz')
        self.assertTrue(found['run'].taken)
        self.assertEqual(found['spread'].kernel, 'zam_vec3_turn_y')
        self.assertFalse(found['spread'].taken)
        self.assertIsNone(found['twice'].kernel)

    def test_keeps_each_steps_call_as_written(self):
        steps = self.found(SOURCE)['drawn'].steps
        self.assertEqual([(letters, str(call)) for letters, call in steps], [
            ('T', 'njTranslateV(NULL, pos)'), ('Y', 'njRotateY(NULL, y)'), ('point', 'njCalcPoint(NULL, at, at)'),
            ('call', 'njCnkDrawObject(object(y))')])

    def test_reads_a_guarded_window_from_its_matching_side(self):
        window = self.found(GUARDED)['turn']
        self.assertEqual((window.shape, window.marks), ('Z X Y vector', {'guarded'}))
        self.assertIn('zam_vec3_turn_yxz(work->ang.x', window.replaced)

    def test_gives_the_first_float_of_each_spelling_of_a_vector(self):
        self.assertEqual(windows.first_floats('&work->pos'), {'&work->pos.x'})
        self.assertEqual(windows.first_floats('pos'), {'&pos->x'})
        self.assertEqual(windows.first_floats('(NJS_POINT3 *)object->pos'), {'object->pos'})
        self.assertEqual(windows.first_floats('points + i'), {'&(points + i)->x'})
        # a cast binds tighter than +, and - is no member
        self.assertEqual(windows.first_floats('(V *)p + 1'), {'&((V *)p + 1)->x'})
        self.assertEqual(windows.first_floats('p-1'), {'&(p-1)->x'})
        # a macro's call binds as tightly as a name
        self.assertEqual(windows.first_floats('&TRACK(task)->pivot'), {'&TRACK(task)->pivot.x'})

    def test_reads_an_integer_literal_as_its_count_of_levels(self):
        for count, levels in (('2', 2), ('2U', 2), ('0x2', 2), ('010', 8), ('PUSHES', 1)):
            self.assertEqual(windows.pops(windows.Call('njPopMatrix', [count], 1, 0, 0)), levels)

    def test_a_pop_past_the_windows_depth_closes_none(self):
        window, = windows.windows('a.c', TURN.replace('njPopMatrixEx()', 'njPopMatrix(2)'))
        self.assertFalse(window.closed)

    def test_lists_a_window_inside_another(self):
        outer = TURN.replace('#ifdef', '    matrix_push_unit();\n#ifdef').replace('#endif', '#endif\n    njPopMatrixEx();')
        self.assertEqual([(window.line, window.shape, window.pop.line) for window in windows.windows('a.c', outer)],
                         [(3, 'X vector', 12), (7, 'X vector', 10)])

    def test_reads_a_directives_continued_lines_as_the_directive(self):
        text = TURN.replace('{\n', '{\n#define UNUSED() \\\n    matrix_push_unit(); njPopMatrixEx();\n')
        self.assertEqual([window.line for window in windows.windows('a.c', text)], [8])

    def test_reads_each_spelling_of_a_guard_alike(self):
        self.assertEqual(self.found(INVERSE)['turn'].marks, {'guarded'})
        self.assertEqual(checked(INVERSE), [])
        for spelled in ('#if defined(NONMATCHING)', '#if defined NONMATCHING'):
            self.assertEqual(checked(TURN.replace('#ifdef NONMATCHING', spelled)), [])
        self.assertEqual(checked(INVERSE.replace('#ifndef NONMATCHING', '#if !defined(NONMATCHING)')), [])


class Check(TreeTest):
    def test_a_guard_can_replace_a_larger_calculation_with_no_turn_kernel(self):
        # The land clip calculation folds the addition after the pop into the rotation.
        clip = """\
void clip(void)
{
#ifdef NONMATCHING
    x = __builtin_fmaf(xz, sine, origin);
#else
    njPushMatrix(&_nj_unit_matrix_);
    njRotateY(NULL, y);
    njRotateX(NULL, x);
    njCalcPoint(NULL, &offset, &offset);
    njPopMatrixEx();
    x = origin + offset.x;
#endif
}
"""
        self.assertEqual(checked(clip), [])
        for tail in ('', 'x = origin + other.x;', 'offset.x = 0;', 'log("offset.x");'):
            with self.subTest(tail=tail):
                self.assertIn('take no kernel: Y X point', checked(clip.replace('x = origin + offset.x;', tail))[0])
        stray = clip.replace('x = __builtin_fmaf(xz, sine, origin)', 'zam_vec3_turn_x(x, &v.x, &w.x)')
        self.assertIn('zam_vec3_turn_x stands in for no window', checked(stray)[0])

    def test_passes_a_call_that_takes_the_windows_angles_and_vectors(self):
        self.write('a.c', GUARDED)
        self.assertEqual(run(windows.main, '--check', 'a.c'), (0, ''))

    def test_fails_each_argument_the_window_does_not_give(self):
        self.write('a.c', GUARDED.replace('-work->ang.y, work->ang.z, &v->x, &p->x',
                                          'work->ang.y, work->ang.z, v, &p->x'))
        status, said = run(windows.main, '--check', 'a.c')
        self.assertEqual(status, 1)
        self.assertEqual([line.split(': ', 1)[1] for line in said.splitlines()], [
            "a.c:7: turn: zam_vec3_turn_yxz's argument 2 is work->ang.y, where the window gives -work->ang.y",
            "a.c:7: turn: zam_vec3_turn_yxz's argument 4 is v, where the window gives &v->x"])

    def test_fails_another_kernel_and_a_window_no_kernel_takes(self):
        self.write('a.c', GUARDED.replace('zam_vec3_turn_yxz', 'zam_vec3_turn_zxy'))
        status, said = run(windows.main, '--check', 'a.c')
        self.assertEqual((status, said.split(': ', 1)[1]),
                         (1, "a.c:7: turn: the guard's other side must be one call of zam_vec3_turn_yxz, and no more"))
        unexact = "a.c:7: turn: the guard's matching side must be the window, from its push to its pop, and no more"
        for moved in ('#endif\n    njPopMatrixEx();', '    njPopMatrixEx();\n    p->y = 2.0F;\n#endif'):
            self.write('a.c', GUARDED.replace('    njPopMatrixEx();\n#endif', moved))
            status, said = run(windows.main, '--check', 'a.c')
            self.assertEqual((status, said.split(': ', 1)[1]), (1, unexact))
        self.write('a.c', GUARDED.replace('#else\n', '#else\n    p->y = 2.0F;\n'))
        status, said = run(windows.main, '--check', 'a.c')
        self.assertEqual((status, said.split(': ', 1)[1]), (1, unexact.replace(':7:', ':8:')))
        self.write('a.c', GUARDED.replace('    njRotateY(NULL, -work->ang.y);\n', '    njRotateY(NULL, -work->ang.y);\n'
                                          '    njCalcVector(NULL, v, p);\n'))
        status, said = run(windows.main, '--check', 'a.c')
        self.assertEqual((status, said.split(': ', 1)[1]), (1, 'a.c:7: turn: a guard holds a window whose shape and '
                                                               'marks take no kernel: Z X Y vector vector'))

    def test_fails_a_call_that_is_not_its_own_statement(self):
        unlike = "a.c:{}: turn: the guard's other side must be one call of zam_vec3_turn_x, and no more"
        for line, other in ((6, '    if (0) zam_vec3_turn_x(a, &v->x, &w->x);\n'),
                            (7, '    zam_vec3_turn_x(a, &v->x, &w->x);\n    ++ticks;\n'),
                            (8, '#if 0\n    zam_vec3_turn_x(a, &v->x, &w->x);\n#endif\n')):
            self.assertEqual(problems(TURN.replace('    zam_vec3_turn_x(a, &v->x, &w->x);\n', other)),
                             [unlike.format(line)])
        self.assertEqual(problems(INVERSE.replace('zam_vec3_turn_x(a, &v->x, &w->x)', 'wrong()')),
                         [unlike.format(4)])

    def test_reads_each_group_after_a_guards_first_as_its_other_side(self):
        # SHC skips #ifdef NONMATCHING's group and takes the #elif's, which holds the window. The #elif lies in the
        # guard, so no call passes beside it
        unexact = "a.c:{}: turn: the guard's matching side must be the window, from its push to its pop, and no more"
        chained = TURN.replace('#else', '#elif defined(DREAMCAST)')
        for call in ('zam_vec3_turn_x(a, &v->x, &w->x)', 'wrong()'):
            with self.subTest(call=call):
                self.assertEqual(problems(chained.replace('zam_vec3_turn_x(a, &v->x, &w->x)', call)),
                                 [unexact.format(6)])
        self.assertEqual(problems(TURN.replace('#else', '#elif OTHER\n    wrong();\n#else')), [unexact.format(8)])

    def test_checks_a_guarded_window_in_an_old_style_definition(self):
        # its body follows the declarations of its parameters, not its declarator's )
        old = TURN.replace('void turn(Angle a, NJS_VECTOR *v, NJS_VECTOR *w)\n',
                           'void turn(a, v, w)\nAngle a;\nNJS_VECTOR *v, *w;\n')
        self.assertEqual([window.function for window in windows.windows('a.c', old)], ['turn'])
        self.assertEqual(problems(old), [])
        self.assertEqual(problems(old.replace('zam_vec3_turn_x(a, &v->x, &w->x)', 'wrong()')), [
            "a.c:8: turn: the guard's other side must be one call of zam_vec3_turn_x, and no more"])

    def test_checks_a_guarded_window_inside_another(self):
        outer = TURN.replace('#ifdef', '    matrix_push_unit();\n#ifdef').replace('#endif', '#endif\n    njPopMatrixEx();')
        self.assertEqual(problems(outer), [])
        self.assertEqual(problems(outer.replace('zam_vec3_turn_x(a, &v->x, &w->x)', 'wrong()')), [
            "a.c:7: turn: the guard's other side must be one call of zam_vec3_turn_x, and no more"])

    def test_fails_a_pop_it_cannot_count_or_that_pops_past_the_window(self):
        self.assertEqual(problems(TURN.replace('njPopMatrixEx()', 'njPopMatrix(1U)')), [])
        self.assertEqual(problems(TURN.replace('njPopMatrixEx()', 'njPopMatrix(PUSHES)')), [
            'a.c:6: turn: njPopMatrix(PUSHES) pops levels that no number counts, so the window may close elsewhere'])
        self.assertEqual(problems(TURN.replace('njPopMatrixEx()', 'njPopMatrix(2)')), [
            'a.c:6: turn: a guard holds a window that no pop takes back to the depth it opened at'])

    def test_compares_each_argument_with_its_literals(self):
        self.assertEqual(problems(TURN.replace('(NULL, a)', "(NULL, angles[')'])").replace('(a,', "(angles[')'],")), [])
        self.assertEqual(problems(TURN.replace('(NULL, a)', "(NULL, angles['A'])").replace('(a,', "(angles['B'],")), [
            "a.c:6: turn: zam_vec3_turn_x's argument 1 is angles['B'], where the window gives angles['A']"])
        # the spaces between tokens are one space, and those inside a literal are its own
        self.assertEqual(problems(TURN.replace('(NULL, a)', '(NULL, angles[sizeof(\n        "a b")])').replace(
            '(a,', '(angles[sizeof( "a b")],')), [])
        self.assertEqual(problems(TURN.replace('(NULL, a)', '(NULL, angles[sizeof("a  b")])').replace(
            '(a,', '(angles[sizeof("a b")],')), [
            'a.c:6: turn: zam_vec3_turn_x\'s argument 1 is angles[sizeof("a b")], where the window gives '
            'angles[sizeof("a  b")]'])

    def test_fails_a_kernel_call_that_stands_in_for_no_window(self):
        stray = ("a.c:{}: turn: zam_vec3_turn_x stands in for no window: it must be the non-matching side of a guard "
                 "whose matching side is the window it replaces")
        # the push moved out before the guard, which leaves the port's stack a level deeper, and a guard whose
        # matching side holds no push
        moved = TURN.replace('#ifdef', '    matrix_push_unit();\n#ifdef').replace('#else\n    matrix_push_unit();\n',
                                                                                 '#else\n')
        self.assertEqual(checked(moved), [stray.format(5)])
        self.assertEqual(checked(TURN.replace('    matrix_push_unit();\n', '')), [stray.format(4)])
        # a guard that holds the call alone, and another whose matching side is the window
        split = TURN.replace('#else\n', '#endif\n#ifdef NONMATCHING\n#else\n')
        self.assertEqual(checked(split), [
            "a.c:8: turn: the guard's other side must be one call of zam_vec3_turn_x, and no more", stray.format(4)])
        # a guard that holds no window and calls no kernel is the port's own
        self.assertEqual(checked(TURN + '#ifdef NONMATCHING\nint port(void)\n{\n    return 1;\n}\n#endif\n'), [])

    def test_fails_a_guard_that_an_if_an_else_or_a_loop_takes_alone_as_its_body(self):
        alone = ("a.c:{}: turn: {} follows what takes it alone as its body, an if, an else or a loop's head: braces "
                 "must hold the guard")
        for head in ('if (enabled)', 'if (enabled) {\n    } else', 'while (count--)', 'for (;;)'):
            with self.subTest(head=head):
                lines = head.count('\n') + 1
                self.assertEqual(checked(TURN.replace('#ifdef', f'    {head}\n#ifdef')), [
                    alone.format(6 + lines, 'matrix_push_unit()'), alone.format(4 + lines, 'zam_vec3_turn_x')])
        # an if of the matching side alone, before the guard
        matching = TURN.replace('#ifdef', '#ifdef NONMATCHING\n#else\n    if (enabled)\n#endif\n#ifdef')
        self.assertEqual(checked(matching), [alone.format(10, 'matrix_push_unit()')])
        for braced in ('if (enabled) {\n', 'done:\n', 'f();\n'):
            with self.subTest(braced=braced):
                self.assertEqual(checked(TURN.replace('#ifdef', f'    {braced}#ifdef').replace(
                    '#endif', '#endif\n    }' if braced.endswith('{\n') else '#endif')), [])

    def test_fails_a_step_whose_arguments_call_or_change_something(self):
        for angle in ('advance()', 'a[i++]', '(*get_angle)()', 'turns[i](a)', 'a <<= 1', 'a >>= 1'):
            self.assertEqual(problems(TURN.replace('(NULL, a)', f'(NULL, {angle})').replace('(a,', f'({angle},')), [
                f'a.c:6: turn: njRotateX(NULL, {angle}) calls or changes something in its arguments, which its '
                "kernel's call may run in another order or not at all"])

    def test_passes_a_step_whose_arguments_compare_or_group(self):
        for angle in ('a <= b', 'a >= b', 'a == b', '(a + b) * (c - d)', '-(a)', 'turns[i] >> 1'):
            with self.subTest(angle=angle):
                self.assertEqual(problems(TURN.replace('(NULL, a)', f'(NULL, {angle})').replace('(a,', f'({angle},')),
                                 [])

    def test_reads_an_accessor_macro_of_the_file_in_an_argument_as_no_call(self):
        # a function-like macro whose definitions call and change nothing, but by another such macro, stands for an
        # expression. one whose body calls or changes something, or that the file doesn't define, reads as a call
        placed = PLACED.replace('{track}', 'TRACK')
        for track, said in (('(&OWN(task)->path)', []), ('((struct own *)(task)->motion.p)', []),
                            ('(next(task))', ['TRACK']), ('((task)->hits++)', ['TRACK']), (None, ['TRACK'])):
            with self.subTest(track=track):
                defined = f'#define TRACK(task) {track}\n' if track else ''
                self.assertEqual(problems(ACCESSOR + defined + placed), [
                    f'a.c:{8 if track else 7}: place: njTranslateEx(&{name}(task)->pivot) calls or changes something '
                    "in its arguments, which its kernel's call may run in another order or not at all"
                    for name in said])

    def test_fails_a_push_whose_argument_calls_or_changes_something(self):
        # the unit matrix replaces the matrix the push takes, and the kernel's call drops what its argument runs
        for matrix, said in (('NULL', []), ('&base', []), ('next_matrix()', [
                "a.c:6: turn: njPushMatrix(next_matrix()) calls or changes something in its arguments, which its "
                "kernel's call may run in another order or not at all"])):
            with self.subTest(matrix=matrix):
                pushed = TURN.replace('matrix_push_unit();', f'njPushMatrix({matrix});\n    njUnitMatrix(NULL);')
                self.assertEqual(problems(pushed), said)

    def test_fails_a_step_short_of_the_arguments_it_compares(self):
        self.assertEqual(problems(TURN.replace('njRotateX(NULL, a)', 'njRotateX(NULL)')), [
            'a.c:6: turn: njRotateX(NULL), on line 7, takes too few arguments for its step'])
        self.assertEqual(problems(TURN.replace('njCalcVector(NULL, v, w)', 'njCalcVector(NULL, v)')), [
            'a.c:6: turn: njCalcVector(NULL, v), on line 8, takes too few arguments for its step'])

    def test_reads_the_pops_own_semicolon(self):
        for spelled in ('njPopMatrixEx() ;', 'njPopMatrixEx() /* done */;'):
            self.assertEqual(problems(TURN.replace('njPopMatrixEx();', spelled)), [])
        self.assertEqual(problems(TURN.replace('njPopMatrixEx();', 'njPopMatrixEx(); ++ticks;')), [
            "a.c:6: turn: the guard's matching side must be the window, from its push to its pop, and no more"])


class Main(TreeTest):
    def test_checks_the_guarded_windows_and_kernel_calls_of_a_header(self):
        self.write('src/a.c', TURN)
        self.write('modules/b.h', TURN.replace('&v->x, &w->x', '&w->x, &v->x'))
        status, said = run(windows.main, '--check')
        self.assertEqual((status, [line.split(': ', 1)[1] for line in said.splitlines()]), (1, [
            "modules/b.h:6: turn: zam_vec3_turn_x's argument 2 is &w->x, where the window gives &v->x",
            "modules/b.h:6: turn: zam_vec3_turn_x's argument 3 is &v->x, where the window gives &w->x"]))
        self.write('modules/b.h', TURN.replace('    matrix_push_unit();\n', ''))
        status, said = run(windows.main, '--check')
        self.assertEqual((status, said.split(': ', 1)[1]), (1, (
            'modules/b.h:4: turn: zam_vec3_turn_x stands in for no window: it must be the non-matching side of a guard '
            'whose matching side is the window it replaces')))


class Summary(TreeTest):
    def test_counts_each_shape_and_the_sources_that_hold_most(self):
        self.write('src/a.c', SOURCE)
        self.write('modules/b.c', GUARDED)
        self.assertEqual(run(windows.main), (0, """\
shape                windows  sources  calls  spread  branches  guarded  kernel
Z X Y vector               2        2      0       0         0        1  zam_vec3_turn_yxz
T Y point                  1        1      1       1         1        0  zam_vec3_place_y
X vector U S vector        1        1      0       0         0        0  -
Y point point              1        1      1       0         0        0  -
Y vector                   1        1      0       1         0        0  zam_vec3_turn_y
Z vector                   1        1      1       0         0        0  zam_vec3_turn_z
7 windows in 2 sources. 5 take a kernel's shape, 2 of them in one run of statements, and 1 of those are guarded
2 more, which --list names: an njUnitMatrix(NULL) that opens no window, or a window that no pop closes

sources with the most windows
      6  src/a.c
      1  modules/b.c
"""))

    def test_lists_each_window_on_a_line(self):
        self.write('a.c', SOURCE)
        status, said = run(windows.main, '--list', 'a.c')
        self.assertEqual(said.splitlines()[1:3], [
            'a.c:14: spread: njPushMatrix(NULL): Y vector [spread]: Y njRotateY(NULL, 0x4000); '
            'vector njCalcVector(NULL, v, v)',
            'a.c:24: drawn: matrix_push_unit(): T Y point [calls] [spread] [branches]: T njTranslateV(NULL, pos); '
            'Y njRotateY(NULL, y); point njCalcPoint(NULL, at, at); call njCnkDrawObject(object(y))'])
        self.assertEqual(said.splitlines()[4:7], [
            'a.c:44: twice: njUnitMatrix(NULL) opens no window',
            'a.c:49: open: njPushMatrixEx(): (none), which no pop closes: ',
            'a.c:60: nested: njPushMatrix(&_nj_unit_matrix_): Y point point [calls]: Y njRotateY(NULL, 0x4000); '
            'call njPushMatrix(m); point njCalcPoint(NULL, p, p); call njPopMatrix(1); point njCalcPoint(NULL, p, p)'])


class Tree(TreeTest):
    def test_each_guarded_window_of_the_tree_calls_its_kernel_as_the_form_says(self):
        checked = subprocess.run([sys.executable, str(ROOT / 'tools/windows.py'), '--check'], cwd=ROOT,
                                 capture_output=True, text=True, check=False)
        self.assertEqual((checked.returncode, checked.stderr), (0, ''))
