# Tutorial popup hidden after one tick when blocker group dies early

Area: config/front-end
Where: app/tutorial_shell.cpp

If a blocker group is fully destroyed before its hit phase starts (splash through the lintel slot), `k_shielded`/`k_mixed` complete at once, but the SHIELDS or GRENADES popup is in the view for about one tick and `TutorialShell` hides it as soon as the view stops reporting it, so the player never reads it (the grants still happen). Fix: the shell keeps a popup until it is dismissed.
