# SF2 Gorzek communication and weapon tests

The [Starflight Resource Pages walkthrough, step 18](https://www.starflt.com/tables/index.php/starflight2/beat-game-steps/)
reports a silent Gorzek at 28,79 planet 4 and suggests slowing down the
computer. This is a credible failure mode in the DOS program. The
reference SDL build keeps the normal speed profile. It has no forced
response, artificial minimum chance or extended deadline.

## Where communication can stall

[COMM-OV](../../starflt2-out/overlays/COMM-OV.c) gets its originator from
(AORIGI). In the supplied pair the instance at B 0x9cce is class 52,
species 18. Its byte at +12 is 20. [COMMSPEC-OV](../../starflt2-out/overlays/COMMSPEC-OV.c)
maps species 18 through SA-CASE to the three word addresses in F485,
including GORZEK>UHL at EB64.

1. MODGAME times 100,000 NOPs and writes MPS at 53a9. In the measured
   runs faster machines produced larger integer divisors.
2. WF328 calls WF2C6. Initialization temporarily scales the talk value,
   then puts the raw 20 back. We measured posture 4. After resetting
   the rule cache with DISTRAC, the first TALK evaluation in this fixture
   calls the scaling code again. Sampling only the initialization misses
   the eventual zero. WE5FE computes integer (input × 5) / MPS.
   For input 20, MPS above 100 gives zero. The 10, 25, 30, 40 and 50
   branches can reach zero at different speeds.
3. WE9C8 tests a random number against %TALK, applies another random
   filter and checks the originator for children. Posture 1 bypasses
   these gates. A positive vessel count is still required. Failed tests
   advance OK-TALK to at least TIME + 50. The surrounding rules also
   check time, posture and message state. A zero threshold can therefore
   prevent a reply indefinitely in a specific state. No single delay
   guarantees that a reply will arrive.
4. WDBD6 assigns species 18 a phrase limit of 1000. WE95A compares
   a count against that value. This is separate from elapsed time.

| Engine | MPS observed | Base 20 after scaling | WE9C8 passes in 200 calls |
| --- | ---: | ---: | ---: |
| DOSBox normal core 1500 | 4 | 25 | 5 |
| DOSBox 3000 | 9 | 11 | 3 |
| SDL 3090 instructions/ms | 9 | 11 | 3 |
| DOSBox 6000 | 19 | 5 | 1 |
| DOSBox 30000 | 72 | 1 | unmeasured |
| DOSBox 60000 | 297 | 0 | 0 |

These are observations with one deterministic sequence, not independent
estimates of response probability. The loop invokes the predicate directly
with one vessel and posture 4, bypassing the scheduler between calls.
At 60000 cycles posture 1 passed 200/200 even with %TALK zero. With no
vessel the SDL test passed 0/200. At high speeds the original benchmark
is short and timer precision matters. Use the observed MPS for diagnosis.

## Three clocks and the artifact gate

- WDD15 sets OK-TALK from a message count times 27 and a speaker-dependent
  term. WF51D waits for TIME to exceed OK-TALK or a terminal event.
- WDD35 arms WD927 for 15,000 guest milliseconds. WEA9C checks strict
  expiry. The SDL test passed after about 15 seconds. DOSBox at 3000
  cycles observed the first positive poll 11 guest milliseconds late.
- GORZEK>UHL first invokes OV?ART for the UHL weapon, artifact 54.
  Fresh cargo failed the check. A temporary class 11 box of species 15
  containing a class 28 item of species 54 passed. WE84F consumes a
  pending key, draws the buttons, initializes them and sets TIRED-T to
  TIME + 60,000. Its loop stops on a trigger or strict TIME > TIRED-T.
  The first button and a trigger are both needed for Yes. Cancel also
  sets STOP-C. A timeout alone gives a negative result.

In the SDL prompt fixture the timer armed at scheduler 6561 ms, with
TIME 20351 and deadline 80351. Yes at 66570 ms passed. With no input,
TIME was 80353 at scheduler 66571 ms and the result was negative.
A key scheduled for 66575 ms went unconsumed. Guest TIME and the SDL
scheduler have different origins and granularity. Check the guest values
when investigating a boundary. Yes, No and Cancel were also exercised
well inside the window. DOSBox accepted Yes at both 3000 and 60000
cycles. A 3000-cycle run without a reply returned negative.

## What these tests establish

Run `make test-sf2-comm` and `make test-dos-comm` with the reference
files. [The harness](../../tests/sf2_comm.py) redirects PORTM on temporary
media to exercise the original DOS words. It sets the originator and
cargo separately from navigation. The prompt fixture stops at the
decision, skipping EDL effects and the outgoing response animation.
A deliberate DOS exit reports the result. The SDL replay validator
rejects the absent save as expected. The tests also require the
specific exit code, trace fields and timing.

The separate WEA63 tests compare both changed blocks after an immediate
exit and after SAVE-BU. Only the weapon button was durable in the first
case. The later flush also persisted the artifact name. Both results
matched across DOS and SDL. See [the record offsets](../saves/disk-write-findings.md#the-sf2-weapon-change-has-two-persistence-boundaries).
The transfer test carries just those two verified records to clean media,
runs DOS Save & Quit, verifies LASTSAVE, resumes in SDL and checks both
block fingerprints in the second archive. This isolates record persistence.
It does not simulate removal of the encounter, the complete inventory
or the ending.

For an uninterrupted encounter capture use
`SF_COMM_TRACE=1 dist/sdl/sf2/emulatesdl --record build/gorzek.sfr`
with a fresh recording filename. The terminal logs guest time, MPS,
originator, posture, vessel count, selected communication writes and the
two weapon record changes. The optional trace observes writes during
COMM-OV and COMMSPEC-OV. A repeated unchanged scalar can be omitted.
A natural approach, hail, acceptance, departure, save and final weapon
use would test the full chain and any intervening posture changes.
