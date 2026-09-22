architecture pass:
  * checker red for quite some time, needs to be fixed
  * first add some manual leave headers and make a blueprint for better dispatch
    => this could be done before color customization 
  * do a net-code pass w/ agent => events did often need rework, there should be a clear cut:
    * events are client side dominated, server side acknowledged (most)
  * dependency cutter keymapper check (state in (context aware), keys in, context-aware commands out)
  * no bleed from physics defines outwards, suit and weapon constants are not physics but game specific!