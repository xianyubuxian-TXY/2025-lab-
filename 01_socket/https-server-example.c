#include <errno.h>
#include <unistd.h>
#include <malloc.h>
#include <string.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <netinet/in.h>
#include <resolv.h>
#include "openssl/ssl.h"
#include "openssl/err.h"
/*
void handle_https_request(SSL* ssl)
{
    const char* response="HTTP/1.0 200 OK\r\nContent-Length: 27\r\n\r\nCNLab 2: Socket programming";
    //SSL_accept() 用于执行 SSL/TLS 握手，建立加密连接
	if (SSL_accept(ssl) == -1){
		perror("SSL_accept failed");
		exit(1);
	}
    else {
		char buf[1024] = {0};
		//bytes 存储实际读取的字节数。如果读取失败（返回负数），程序会输出错误信息并退出。
        int bytes = SSL_read(ssl, buf, sizeof(buf));
		if (bytes < 0) {
			perror("SSL_read failed");
			exit(1);
		}
		//SSL_write() 将预先定义的 response 响应写入 SSL 连接,将加密响应并发送给客户端。
        SSL_write(ssl, response, strlen(response));
    }
	//获取与当前 SSL 会话关联的文件描述符（即套接字描述符）。通过这个套接字描述符，程序能够关闭连接。
    int sock = SSL_get_fd(ssl);
    SSL_free(ssl);
    close(sock);
}

int main()
{
	// init SSL Library,SSL是一种用于保护互联网通信安全的加密协议,当代SSL 已被 TLS 替代
	SSL_library_init(); //初始化 OpenSSL 库的 SSL/TLS 功能。
	OpenSSL_add_all_algorithms(); //加载所有加密算法
	SSL_load_error_strings(); //加载 OpenSSL 错误消息字符串

	// enable TLS method
	const SSL_METHOD *method = TLS_server_method();
	SSL_CTX *ctx = SSL_CTX_new(method);

	// load certificate and private key
	if (SSL_CTX_use_certificate_file(ctx, "./keys/cnlab.cert", SSL_FILETYPE_PEM) <= 0) {
		perror("load cert failed");
		exit(1);
	}
	if (SSL_CTX_use_PrivateKey_file(ctx, "./keys/cnlab.prikey", SSL_FILETYPE_PEM) <= 0) {
		perror("load prikey failed");
		exit(1);
	}

	// init socket, listening to port 443
	int sock = socket(AF_INET, SOCK_STREAM, 0);
	if (sock < 0) {
		perror("Opening socket failed");
		exit(1);
	}
	//通过调用 setsockopt() 来启用 SO_REUSEADDR 选项，允许重用本地地址。
	//这种设置特别有用，例如，在开发网络服务器时，快速重启服务器，或者在短时间内重用某个端口。
	int enable = 1;
	if (setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &enable, sizeof(int)) < 0) {
		perror("setsockopt(SO_REUSEADDR) failed");
		exit(1);
	}

	//配置一个 sockaddr_in 结构体，该结构体用于指定网络通信中的地址和端口,这个结构体通常用于存储 IPv4 地址信息。。
	
		struct sockaddr_in {
    		short 	sin_family;    // 地址族（AF_INET 表示 IPv4）
    		unsigned short sin_port;   // 端口号（16 位）
    		struct in_addr sin_addr;   // IP 地址（32 位）
    		char sin_zero[8];   // 保持结构体大小与 sockaddr 一致
		};
	
	//这段代码配置了一个 sockaddr_in 结构体
	struct sockaddr_in addr;
	bzero(&addr, sizeof(addr)); //bzero 函数用于将 addr 结构体中的所有字节清零,memset(&addr, 0, sizeof(addr)); 是一个更推荐的做法，
	addr.sin_family = AF_INET;
	addr.sin_addr.s_addr = INADDR_ANY; //INADDR_ANY 是一个特殊的常量，表示允许套接字绑定到所有可用的网络接口（即监听来自所有 IP 地址的连接）。
	//网络字节序（Network Byte Order）是大端序（Big-endian），而主机字节序通常是小端序（Little-endian）
	//，所以在套接字编程中，使用 htons() 将端口号转换为正确的字节序。
	addr.sin_port = htons(443); 

	//将服务器的套接字绑定到 443 端口
	if (bind(sock, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
		perror("Bind failed");
		exit(1);
	}
	listen(sock, 10);  //10：是等待连接队列的大小，表示可以同时排队等待的最大连接数

	while (1) {
		struct sockaddr_in caddr;
		//用于存储客户端地址结构体的大小。在 accept() 函数中，len 会传递给操作系统，用来确定地址结构体的大小。
		socklen_t len;
		//accept() 成功时返回一个新的套接字描述符 csock，该套接字用于与客户端进行通信。
		int csock = accept(sock, (struct sockaddr*)&caddr, &len);
		if (csock < 0) {
			perror("Accept failed");
			exit(1);
		}
		//SSL_new() 函数用于创建一个新的 SSL 对象 ssl，用于后续的 SSL/TLS 握手和加密通信。
		//ctx 是之前通过 SSL_CTX_new() 创建的 SSL 上下文，包含了 SSL 配置（如证书、密钥、加密方法等）。
		SSL *ssl = SSL_new(ctx); 
		//将 csock 文件描述符与 ssl 对象关联起来。此时，ssl 对象会使用 csock 进行加密通信。
		SSL_set_fd(ssl, csock);
		//这个函数应该负责 SSL 握手、解析请求并返回响应（如处理 HTTP 请求和返回加密的 HTTP 响应）。具体实现会涉及 SSL/TLS 协议的处理，包括加密和解密操作。
		handle_https_request(ssl);
	}

	close(sock);
	SSL_CTX_free(ctx);

	return 0;
}
*/
	