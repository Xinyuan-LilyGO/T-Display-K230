# 应用数据备份与恢复

设置 → 备份与恢复可以导出、导入 `.k230backup` 文件。默认文件为
`/root/backups/latest.k230backup`；可以在页面修改文件路径。

1. 在旧设备选择“导出备份”，等待成功。
2. 开启 MTP，在电脑打开 `root/backups`，将备份复制到电脑。
3. 在新设备开启 MTP，将备份复制到 `root/backups`。
4. 打开新设备设置 → 备份与恢复，选择对应文件并导入。
5. 成功后重启设备，使所有应用加载恢复后的设置。

导入替换备份中的同名文件；未包含的文件保留。备份包括 Launcher 设置和
HA 卡片、HA 服务器地址及 token、Online Music 设置、本地音乐音量、
Wi-Fi 保存的配置，以及 NES/Game Boy ROM 和存档。音乐音频、照片、录像、
系统程序和临时播放队列不包含在备份中。

备份包含私密凭据，文件默认仅设备 root 可读写。MTP 开启时连接的电脑可访问
备份和配置；请只连接可信电脑，使用后关闭 MTP。归档使用版本化格式和
SHA-256 校验，导入先验证全部文件，再替换应用数据；损坏、路径穿越、重复
路径或符号链接会被拒绝。单文件上限 4 GiB，文件数上限 20000。
导入需有足够空间存放恢复文件及被替换文件；操作过程中保持供电。

# 在电脑编辑 Home Assistant

HA 服务器配置位于 MTP 的 `root/app-data/home_assistant.json`。
旧版本的隐藏配置会在首次启动 HA 时自动迁移到该位置。若尚未配置服务器，
可在电脑创建这个 JSON 文件，或先在设备的 HA 设置中保存一次。

```json
{
  "base_url": "http://homeassistant.local:8123",
  "token": "REPLACE_WITH_YOUR_ACCESS_TOKEN",
  "selected_entities": ["light.living_room"]
}
```

在电脑保存修改后，已启动的 HA 后台约一秒内重新加载地址、token 和实体选择，
随后发起刷新；无需重启 Launcher。未打开 HA 时，下次进入会加载此文件。
未完成写入或无效 JSON 保留当前有效配置，完成有效写入后再切换。
设备不在日志、界面或截图中显示 token。不要将真实 token 提交到 Git。
