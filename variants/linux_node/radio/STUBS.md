# Stubs in radio that cost a user something
- No radio chip: the node has no radio of its own; frames go to the air or the bridge. The firmware's own
  channel access (CAD) is not run.
- Without `--radio=` each frame for the radio is dropped. A direct message that nobody answers is then not
  sent again and not marked as failed.
- "IP network ready" for the radio link is always true.
