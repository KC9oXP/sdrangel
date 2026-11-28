<h1>Trunk Tracker feature plugin</h1>

<h2>Introduction</h2>

The Trunk Tracker follows a trunked radio system with SDRangel's [DSD demodulators](../../channelrx/demoddsd/readme.md), as [SDRTrunk](https://github.com/DSheirer/sdrtrunk) does:

  - one DSD demodulator sits on the system's **control channel** and decodes its grants (who talks on which talkgroup, on which frequency and slot), the system identity and the patches;
  - the other DSD demodulators, in the same device, are the **voice channel pool**: the Trunk Tracker retunes one to each call it follows, unmutes it while the call is heard and mutes it when the call ends;
  - a **talkgroup table** gives each talkgroup (and radio) a name, a group, a priority (1 highest to 100 lowest, -1 *do not monitor*) and a record flag. It is imported from an **SDRTrunk playlist** or a CSV file, or edited in place;
  - every call is listed, and can be logged to a CSV file.

Supported now: **P25 Phase 1** control channels (TSBK), with grants to Phase 1 (FDMA) and **Phase 2** (TDMA, both slots of a carrier followed by one demodulator) voice channels, Phase 2 control channels (MAC messages), and the **Motorola** patch (group regroup) messages. DMR Capacity Plus and NXDN trunking are planned next on the same framework.

Call following is SDRTrunk's: a grant takes a free voice channel (or the one already on that frequency); with none free, a call of lower priority is pre-empted; a call ends when its voice channel has been quiet for the hang time, or has heard nothing for the grant timeout after the grant. A patch (supergroup) is followed at the best priority of its member talkgroups. With *One call* only the best call is audible: lowest priority number, then emergency, then the oldest.

<h2>Setting up (example: a P25 system on 800 MHz with a HackRF)</h2>

1. Add the receiving device (HackRF, Airspy, SDRplay...) and tune its center frequency to the middle of the system's site frequencies. Its sample rate (after decimation) must cover the control channel and every voice frequency of the site, plus a margin: 10 to 20 MS/s for a site spread over 851-869 MHz. Keep the device's *Fc pos* on *Cen* when decimating.
2. Add one DSD demodulator for the control channel, and four or more for the voice channels: the *Add* button of the Trunk Tracker adds them to the control channel's device. Leave their protocol on *Auto*.
3. Open the Trunk Tracker (Features > Add feature > Trunk Tracker). Select the control channel's demodulator in *Control*, check the voice channel demodulators in the list, and type the control channel frequencies in MHz in *CC MHz* (several, comma separated, are hunted in turn when the control channel is lost).
4. Import the talkgroups: *SDRTrunk...* reads an SDRTrunk playlist (`%USERPROFILE%\SDRTrunk\playlist\default.xml` on Windows), asks for the alias list and the protocol, and offers the control channel frequencies of the P25 channel that uses that alias list.
5. Check *Track*. The status line turns green with the system identity once the control channel decodes; the *Calls* table fills with the grants.

<h2>Interface</h2>

<h3>Settings</h3>

  - **Track**: follow the grants. Unchecked, the voice channels are left as they are.
  - **Control**: the DSD demodulator on the control channel.
  - **CC MHz**: control channel frequencies, hunted in turn when nothing is decoded for *CC lost*.
  - **System**: a name, written in the call log.
  - Status: the control channel's state and frequency, WACN, system ID, NAC, RFSS and site, the grants and patches heard, and the last warning (frequency outside the device's bandwidth, no free voice channel...).
  - **One call**: only the best call is audible. Unchecked, every followed call plays (mixed).
  - **Skip enc**: do not follow calls granted as encrypted (the DSD demodulator only decodes clear voice).
  - **Unlisted**: follow talkgroups that are not in the table, at priority 100. Unchecked, only the listed talkgroups are followed.
  - **Unit calls**: follow unit to unit (private) calls.
  - **Hang**: quiet time on a voice channel that ends a call (1.5 s).
  - **Grant**: a granted call nothing is heard of in this time is dropped (3 s).
  - **CC lost**: control channel silence before the next frequency is tried (5 s).
  - **Log**: append every call to a CSV file; a relative file name is in `Documents/SDRangel`.
  - **Voice channels**: check the DSD demodulators of the pool. They must be in the same device as the control channel (or in a device that covers the voice frequencies).

<h3>Voice channels</h3>

Each voice channel's demodulator, the frequency it is on, whether it is audible and its calls.

<h3>Talkgroups</h3>

  - **Type**: TG (talkgroup) or Radio (unit, used to name the talker).
  - **ID**, **To**: the identifier, or a range.
  - **Name**, **Group**: shown in the calls.
  - **Priority**: 1 highest to 100 lowest; -1 *do not monitor* (lock out).
  - **Rec**: the record flag of the SDRTrunk alias (kept for the recorder, not used yet).
  - **Protocol**: SDRTrunk's protocol name (APCO25, DMR, NXDN).

The CSV files (*Import CSV*, *Export CSV*) have the columns `type,min,max,protocol,name,group,priority,record,color`.

<h3>Calls</h3>

Start time, duration, talkgroup, alias, source radio and its alias, frequency, TDMA slot, voice channel and status: *followed* while active, then *ended*, *not heard*, *pre-empted*, *next talker*; or why it was not followed: *ignored: do not monitor*, *ignored: encrypted*, *ignored: unit call*, *no free voice channel*. Emergency calls are shown in red.

<h2>Notes</h2>

  - The DSD demodulator receives C4FM. Simulcast P25 sites using CQPSK (LSM) modulation may decode poorly.
  - Phase 2 voice is scrambled with the system's WACN, system ID and NAC: the Trunk Tracker sets them on a voice channel when it tunes it to a TDMA frequency, from the control channel's broadcasts.
  - Each DSD demodulator decimates the device's samples itself: many voice channels at a high device sample rate need a fast processor.
