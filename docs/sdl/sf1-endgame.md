# SF1 victory route and checks

The playtester completed this route in the SDL reference build. The flight
is a manual baseline. The checks below isolate decisions and the award.

## Flight log

1. Create a Human captain, train Navigation to 200 and assign the captain
   to every role. Fit all Class 5 modules, about three cargo pods and
   40 units of Endurium. Launch with `--new --dev` for the 9 million MU test balance.
2. Launch at 125,100. Use the flux from 128,105 to 146,112, or fly
   directly with enough fuel. Steer around unintended systems and flux
   nodes. Fly away from unrelated interdictors.
3. Visit planet 1 at 143,115. Answer the number challenge and wait for
   the ships to disperse. Land at 28°N 4°E and retrieve the Black Egg.
4. Launch and take the flux from 123,126 to 128,143 or fly directly.
   Visit planet 1 at 132,165, pass the same challenge and wait for
   orbit. Land at 46°N 14°E and retrieve the Crystal Orb.
   Whether either pickup requires searching a ruin is unconfirmed.
5. Visit planet 1 at 192,152. Drop the bomb at the ruin at 47°N 45°E.
   Launch and watch the victory sequence.
6. Return to 125,100 and disembark. Open Operations → Evaluations.
   Expect the mission completion message once. Check the balance before
   departure, after the sequence and after Evaluations.

## What the game checks

* COMMSPEC-OV VPROBE# asks up to six questions. Answer YES for a multiple
  of six and NO otherwise. The original thread sets a 15,000 ms deadline
  per question. A timeout uses response 2, which fails either comparison.
* DPART-OV DEPART requires a landed departure with a bomb. The Crystal
  Planet check compares the planet species to 0x17. The bomb must have a
  valid instance with |x−1440| + |y−730| < 10 in internal surface units.
  SITE-OV places the marker at those coordinates. Integer degree labels
  lose precision. Aim at the marker. Missing the nexus can damage the
  planet without destroying it.
* The victory path calls WF09C. The double-cell amount 0x0007A120
  adds 500,000 MU through T+BALANCE and transaction type 3. The game
  stores STARDATE in ?WIN (DS 567c) and sets WMSG (DS 5c53).
  OP-OV WF274 displays the message and clears WMSG. Reading the message
  does not award another payment.

## Regression boundaries

`make test-resume` exercises the original threaded DOS fragments against
the C interpreter. Cases include both responses, timeout, an earlier
failure, the exact nexus and distances nine and ten on either side.
`make test-saves` uses [a test-only dispatcher](../../tests/endgame.c) to
run the original bank and flag instructions at the starport with a
synthetic stardate of 42. It saves with the message pending and restores
twice through the ordinary SDL executable. It checks both balances at
512,000 MU (12,000 starting balance plus the 500,000 award), message count, win date, flag and generation ancestry.
That fixture leaves the planet intact. It cannot validate flight,
interdiction, site generation, planet deletion or the victory cutscene.
The shipping executables contain no test dispatcher.
