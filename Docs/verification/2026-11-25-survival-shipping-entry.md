# Sector Survival: Shipping QA entry and current acceptance

The installed UE 5.8 `UGameInstance::StartGameInstance` discards the positional
startup map and address in a normal Shipping client when
`UE_ALLOW_MAP_OVERRIDE_IN_SHIPPING=0`. The project default is Galaxy. Existing
Survival capture/LAN drivers were initialized only by the Survival controller;
they could not run after such a default-map launch. Source/native checks remain
valid for their tested configuration, but cannot establish the missing Shipping
entry or be substituted for new release evidence.

The narrow opt-in bootstrap consumes the existing explicit
`-PaxSurvivalCapture=Wave|Shop|Run|Performance` or
`-PaxSurvivalLanTest=Host|Client` request. LAN clients also require
`-PaxSurvivalLanAddress=IP:port`. It accepts only the cooked Survival arena and
the existing Survival LAN protocol marker. The ordinary title startup has no
implicit travel. The global map-override setting is unchanged.

An absolute evidence path and an explicit absolute `-UserDir` below that run's
evidence directory are required. Existing SDK/config directories are allowed;
existing capture evidence, evidence for the same LAN role, campaign saves and
player profiles are rejected. A separate bootstrap receipt records completion
only after the actual Survival controller, state and requested network mode
exist. Startup is bounded to 45 seconds. Bootstrap completion does not replace
the capture or LAN driver's actual wave/shop/run evidence.

At this source handoff, no new build, native run, Shipping capture or LAN run has
been executed by the bootstrap author. Root coordinates those checks. In the
latest live user feedback, the Survival menu return, models/animations,
background, spawn density and camera presentation were rejected. The user also
requires one consistent menu style, including New Game and Options. These
acceptance items remain open and are independent of the QA-entry fix; the
release is on hold pending the revised visual and interaction checks.
