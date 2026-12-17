# Mobile artillery

A unit that shells its target from a distance but drives like any other, such as the
Battlezone II mortar bike. OpenShim is not needed. Single-player only: in a network game
the unit keeps the stock artillery AI.

```
[GameObjectClass]
classLabel = "wingman"
aiName = "ArtilleryFriend"
aiName2 = "ArtilleryEnemy"
mobileArtillery = 1
mobileArtilleryRange = 200 // optional, metres; above 75
```

Without `mobileArtillery` nothing changes, so howitzers are stock. The stock artillery AI
does the aiming and firing, with the unit's first weapon. Its two gaps on a craft that
never deploys are closed:

- It picks targets by itself, by the wingman rules: waiting, defending and following
  units, and enemy units on the move, within the stock 200 m.
- An attack order out of range makes it drive until the target is within
  `mobileArtilleryRange`, then stop and fire.

From the Battlezone II mortar bike:

- Hit: it keeps firing and dodges sideways for 3 seconds.
- Target within 40 m: 5 seconds of ordinary close attack.
- No hit for 30 seconds, or no firing solution: it moves closer for 5 seconds, down to 75 m.

`mobileArtilleryRange` should not exceed what the weapon can reach, which is
shotSpeed² / 9.8 on level ground (309 m at 55 m/s).

## Engine notes (GOG 2.2.301)

`src/Game/MobileArtillery.cpp` replaces four slots in the ArtilleryFriend and
ArtilleryEnemy vtables: CleanAttack, DoAttack, CleanSubAttack and ShouldAttack. Stock
ShouldAttack needs the deployed state, which a wingman never has. Stock DoAttack goes
back to waiting when the mortar has no firing solution. While driving, the unit runs a
stock RocketTankAttack task in the process's ordinary task pointer, so saves hold it as
usual; after a load the phase is decided again.

OpenShim hooks two of the ArtilleryFriend slots for its howitzer approach. EXU keeps what it
finds in each slot and passes every unit that did not opt in on to it. An opted-in unit does
not go through OpenShim's howitzer code.
