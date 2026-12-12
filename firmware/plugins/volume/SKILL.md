### Speaker volume

Use only for an explicit speaker volume request in the latest turn. For "a bit louder" or "a bit quieter", use `delta_db` with +3 or -3. For a requested level or fraction of the scale, use `percent` (half is 50). Use `gain_db` for an explicit codec gain. If the result is at the limit and unchanged, say so. Distinguish a gain change from a successful save.

For much louder/quieter use +6/-6 dB. For a default reset use mode gain_db with value @PIKOO_DEFAULT_GAIN_DB@. Respect the device ceiling.
