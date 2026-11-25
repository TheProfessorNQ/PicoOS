# Gage Worksheet

Gage Worksheet is a bounded, keyboard-first PicoOS application for setting up
one-off gage and checking-fixture measurement sheets. A worksheet begins with
part features rather than finished gage elements.

## Version 0.3 display and input

Setup forms retain their controls between input polls. Typing, focus, selection,
measurement cells, validation messages, and export progress repaint their changed
regions; idle polls do not repaint. Full page drawing is reserved for entry and
returning from a different screen. Alt+Tab reverses action/form focus. Home, End,
Delete and caret movement preserve an existing value for editing rather than
triggering first-character replacement. Escape cancels a measurement draft and
restores its saved value. The worksheet file and calculation rules are unchanged.

## Workflow

1. Create a named worksheet in one focus-first form and choose millimeters or
   inches.
2. Add or edit a feature in one persistent form. The **part feature** defaults
   to ID and round. F1 selects ID, F2 selects OD, F3 selects round, and F4 selects
   slot; the same choices remain visible as ordinary buttons.
3. Round features show one diameter field. Slot mode exposes separate width and
   length nominal fields, separate symmetric size tolerances, and separate
   actual-acceptance bands.
4. Enter the `⌖` position tolerance and choose Auto, STAB, GO/NO-GO, or Both.
   Enter commits the focused field and advances; typing into a prefilled field
   replaces its prior value.
5. The editable acceptance bands color each measured gage element. The initial
   suggestion is one tenth of the applicable part tolerance; it is a workflow
   convenience, not a standards claim.
6. Type actuals directly into the generated worksheet. A slot advances from its
   Width cell to its Length cell, then to the next gage element. Empty rows are
   gray, in-tolerance rows are green, and out-of-tolerance rows are red.
7. Export a complete CSV locally. When PicoOS network export is available, the
   same action opens the OS-owned destination picker and sends the closed local
   CSV while retaining the local copy.

The app stores up to six worksheets with sixteen source features each in the
recoverably replaced private `gage-worksheets.gws` file. CSV files are retained
under the app's private `exports/` directory.

## Provisional nominal rules

Version 0.1 makes its initial calculation rule explicit so it can be reviewed
against the user's actual gage-design practice:

- Part limits are nominal minus/plus the entered symmetric size tolerance.
- For an ID, STAB is the lower size limit minus positional tolerance, GO is the
  lower size limit, and NO-GO is the upper size limit.
- For an OD, STAB is the upper size limit plus positional tolerance, GO is the
  upper size limit, and NO-GO is the lower size limit.
- A slot applies the rule independently to its entered width and length.

These are candidate worksheet calculations, not a substitute for the approved
drawing, applicable ASME standard edition, customer rules, wear allowance, or
the shop's gage-maker tolerance policy. The interface and rule set are expected
to be refined from real jobs before production reliance.
