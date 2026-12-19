// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// Adverts: send one now (nearby = zero hop, or to the whole mesh = flood), and on a
// schedule (Settings > Auto advert): when one is due is src/vesper/AdvertSchedule (the
// intervals, the labels); sending it is here.

// as the app's "send advert" does (MyMesh CMD_SEND_SELF_ADVERT): location per the node's
// advert location setting, a mesh advert in the default scope
bool UITask::sendAdvert(bool mesh_wide) {
  NodePrefs* np = the_mesh.getNodePrefs();
  mesh::Packet* pkt = np->advert_loc_policy == ADVERT_LOC_NONE
                          ? the_mesh.createSelfAdvert(np->node_name)
                          : the_mesh.createSelfAdvert(np->node_name, sensors.node_lat, sensors.node_lon);
  if (!pkt) return false;
  if (!mesh_wide) {
    the_mesh.sendZeroHop(pkt);
  } else {
    TransportKey scope;
    memcpy(&scope.key, np->default_scope_key, sizeof(scope.key));
    if (scope.isNull()) {
      the_mesh.sendFlood(pkt, (uint32_t)0, (uint8_t)(np->path_hash_mode + 1));
    } else {
      uint16_t codes[2] = {scope.calcTransportCode(pkt), 0};
      the_mesh.sendFlood(pkt, codes, (uint32_t)0, (uint8_t)(np->path_hash_mode + 1));
    }
  }
  return true;
}

void UITask::advertLoop() {
  vesper::AdvertSchedule::Due due = _adv_sched.tick(millis(), _ui_prefs.adv_nearby, _ui_prefs.adv_mesh);
  if (due != vesper::AdvertSchedule::NONE) sendAdvert(due == vesper::AdvertSchedule::MESH);
}
