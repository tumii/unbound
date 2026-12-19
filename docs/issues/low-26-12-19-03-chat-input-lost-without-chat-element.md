# Typed chat is lost when the HUD set has no chat element

Area: presentation (HUD, chat)
Where: `src/unbound/app/main.cpp`, the chat window draw (`chat_element` lookup in the active HUD layout)

With a HUD set whose layout has no enabled `k_chat` element (the `ego` set), Enter still opens chat input (`shell.routing.chat_input_open`), but the chat window and its `##chat_input` text field are only drawn when a chat element exists. Typed text, `/bot` and `/ready` included, goes nowhere and nothing on screen says so.
Seen while scripting a capture: a client on HUD set `ego` typed `/ready` and the server never received it; the same script on HUD set `voice` worked.

Done when chat input opened under a layout without a chat element either draws a fallback input field or does not open, and a typed command under HUD set `ego` reaches the server or the player sees that chat is unavailable.
