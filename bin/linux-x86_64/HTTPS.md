# NoC Tool HTTPS · Linux x86_64

全静态版本使用 musl 和 OpenSSL，内嵌网页资源。请单独提供与访问域名匹配的 PEM 证书链与私钥。私钥仅授权给服务账户读取。更新证书后重启程序。

在程序所在目录启动，示例默认仅允许本机访问。

```sh
chmod +x noc-tool-https
export NOC_TLS_CERT=/path/to/fullchain.pem
export NOC_TLS_KEY=/path/to/server.key
./noc-tool-https --bind 127.0.0.1 --port 8765
```

局域网共享时将绑定地址改成服务器的内网 IP，通过证书对应的域名和端口访问。该版本没有登录认证，请限制在可信网络使用。原有 noc-tool 和启动脚本仍对应 HTTP 版。

已在 fnOS x86_64 的隔离目录中验证 TLS 1.2、TLS 1.3 及仿真功能。未在 CentOS 7 真机验证。

## SHA-256

```
1e61704cb9808ddc95566b159c9224af3e279a5dd63bd247f58a1c0e560eda81  noc-tool-https
```
