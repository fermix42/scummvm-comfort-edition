# Amiga DejaVu text paging

CE deliberately uses one page advance per complete mouse click or key gesture in Amiga
DejaVu. Pressing a mouse button on Click to Continue advances the text;
holding it does not repeat, and releasing it does not advance the next page.
This is a deliberate usability improvement over the original paging behavior,
rather than a claim of exact input fidelity: the player can read every page
without holding the mouse button or key down. Keyboard continuation advances on
the initial key press; key release and automatic repeat do not advance another page.

This policy is specific to DejaVu continuation in the Amiga interface.
It does not change the other Amiga titles' input
policies, or the accepted Macintosh implementation.

The native regression `devtools/ce/test_macventure_amiga_held_pages.py`
exercises four consecutive opening pages with separate press, hold and
release observations, using mouse or Return input and held or quick gestures.
The console-input probe also checks repeat suppression, both mouse buttons,
main-window feedback, release dispatch and the other Amiga input policies.
