/* empty_preload.c —— 空垫片：不导出任何符号，只验证"注入本身"是否触发检测 */
static int _unused_marker = 1;
int empty_preload_marker(void) { return _unused_marker; }
