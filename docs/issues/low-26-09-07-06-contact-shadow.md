# Fix contact shadow under suits

Area: render-3d
Where: contact shadow; contactShadow; renderer3d_impl.cpp addContactShadow

The contact shadow under the suit (addContactShadow / contactShadow) is one unit of work. Done when each item below is fixed or decided.

- [ ] (a) [contact shadow] There is no contact shadow under the suit (pre-existing).
- [ ] (b) [contactShadow] The contact patch is a hard-edged disc, not a soft patch; the heavy's is wide; on steep slopes it is cut on the uphill side and offset downhill.
- [ ] (c) [renderer3d_impl.cpp addContactShadow] `addContactShadow` returns early for `k_body`, so mid-detail suits lack a ground anchor. Draw the shadow in body mode.
