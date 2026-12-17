/* the PC test's interrupt mask. an interrupt is delivered when a thread's
 * mask comes down to 0 */
#ifndef FAKE_MACHINE_H
#define FAKE_MACHINE_H

#define IMASK_ALL 15
int get_imask(void);
void set_imask(int mask);

#endif
