#include "test_util.h"
#include <stdio.h>

void test_linear_sequence(TestResult *r);
void test_parallel_branches(TestResult *r);
void test_json(TestResult *r);
void test_framing(TestResult *r);
void test_program_compiler(TestResult *r);
void test_commands(TestResult *r);
void test_conditionals(TestResult *r);
void test_safe_state(TestResult *r);
void test_pause_resume(TestResult *r);
void test_io_and_log(TestResult *r);
void test_log_partial_drain(TestResult *r);
void test_needs_sync(TestResult *r);
void test_pwm(TestResult *r);
void test_variable(TestResult *r);
void test_merge_join(TestResult *r);
void test_valve_pulse(TestResult *r);
void test_pulse_prepare_and_stamp(TestResult *r);
void test_response_time_compensation(TestResult *r);
void test_response_time_fanout(TestResult *r);
void test_response_time_mixed_fanout(TestResult *r);
void test_pulse_response_time_command(TestResult *r);
void test_smart_plug(TestResult *r);
void test_smart_plug_rejects_bad_params(TestResult *r);
void test_set_wifi(TestResult *r);
void test_plug_config(TestResult *r);
void test_plug_table(TestResult *r);
void test_wait_fanout(TestResult *r);
void test_pulse_wait(TestResult *r);
void test_update(TestResult *r);
void test_update_commands(TestResult *r);
void test_logic_shortcircuit(TestResult *r);
void test_logic_shortcircuit_cancels_unfired_input(TestResult *r);
void test_timing_reference(TestResult *r);
void test_input_test(TestResult *r);
void test_chrono(TestResult *r);
void test_loop_reentry(TestResult *r);
void test_hardening(TestResult *r);
void test_http_guard(TestResult *r);
void test_peek_log(TestResult *r);

int main(void) {
    TestResult r = {0, 0};

    test_linear_sequence(&r);
    test_parallel_branches(&r);
    test_json(&r);
    test_framing(&r);
    test_program_compiler(&r);
    test_commands(&r);
    test_conditionals(&r);
    test_safe_state(&r);
    test_pause_resume(&r);
    test_io_and_log(&r);
    test_log_partial_drain(&r);
    test_needs_sync(&r);
    test_pwm(&r);
    test_variable(&r);
    test_merge_join(&r);
    test_valve_pulse(&r);
    test_pulse_prepare_and_stamp(&r);
    test_response_time_compensation(&r);
    test_response_time_fanout(&r);
    test_response_time_mixed_fanout(&r);
    test_pulse_response_time_command(&r);
    test_smart_plug(&r);
    test_smart_plug_rejects_bad_params(&r);
    test_set_wifi(&r);
    test_plug_config(&r);
    test_plug_table(&r);
    test_wait_fanout(&r);
    test_pulse_wait(&r);
    test_update(&r);
    test_update_commands(&r);
    test_logic_shortcircuit(&r);
    test_logic_shortcircuit_cancels_unfired_input(&r);
    test_timing_reference(&r);
    test_input_test(&r);
    test_chrono(&r);
    test_loop_reentry(&r);
    test_hardening(&r);
    test_http_guard(&r);
    test_peek_log(&r);

    printf("\n%d passed, %d failed\n", r.passed, r.failed);
    return r.failed == 0 ? 0 : 1;
}
