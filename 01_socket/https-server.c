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
#include <sys/stat.h>
#include <pthread.h>
#define BUFFER_SIZE 1024

void handle_http_request(int client_sock)
{
	char buf[BUFFER_SIZE]={0};
	size_t bytes=read(client_sock,buf,sizeof(buf));
	if(bytes<0)
	{
		perror("read Failed");
		return;
	}
	//解析http
	char method[16],url[256],httpVersion[16];
	sscanf(buf,"%s %s %s",method,url,httpVersion);
	//看是否有Range字段
	char *range=strstr(buf,"Range:");

	//处理最前面的'/'符号
	if(url[0]=='/')
	{
		int i=0;
		for(;url[i]!='\0' && url[i+1]!='\0';i++)
		{
			url[i]=url[i+1];
		}
		url[i]='\0';
	}
	//代开文件
	FILE *file=fopen(url,"rb");
	char response[BUFFER_SIZE];
	//没有该文件,返回状态码 "404 Not Found"
	if(file==NULL)
	{
		sprintf(response,"%s 404 Not Found\r\nContent-Type: text/plain\r\nContent-Length: 13\r\n\r\n404 Not Found",httpVersion);
		write(client_sock,response,13);
		close(client_sock);
		return;
	}
	//存在Range字段,返回状态码"206 Partial Content"
	else if(range)
	{
		//获取文件大小
		struct stat st;
		stat(url,&st);
		size_t fileSize=st.st_size;
		long start=-1,end=-1;
		size_t rangeSize;
		//读取Range的范围start-end
		sscanf(range,"Range: bytes=%ld-%ld",&start,&end);
		//传送的内容大小
		if(end!=-1) rangeSize=end-start+1;
		else rangeSize=fileSize-start;
		//发送响应报文
		sprintf(response,"%s 206 Partial Content\r\nContent-Type: appliccation/octer-stream\r\nContent-Length: %ld\r\n\r\n",httpVersion,rangeSize);

		write(client_sock,response,strlen(response));
		//发送文件内容
		long contentLong;
		fseek(file,start,SEEK_SET); //设置光标
		char file_buffer[BUFFER_SIZE];
		size_t read_bytes_num; //读取的字节
		//end如果没有值(如:100-),则从start开始都发送,否则发送start-end范围的内容
		if(end==-1)
		{
			while((read_bytes_num=fread(file_buffer,1,sizeof(file_buffer),file))>0)
			{
				write(client_sock,file_buffer,read_bytes_num);
			}
		}
		else
		{
			contentLong=end-start+1;
			while(contentLong>0)
			{
				//一次需要读取的字节
				size_t read_bytes_one_time=contentLong<BUFFER_SIZE?contentLong:BUFFER_SIZE;
				read_bytes_num=fread(file_buffer,1,read_bytes_one_time,file);
				if(read_bytes_one_time>0)
				{
					write(client_sock,file_buffer,read_bytes_num);
					contentLong-=read_bytes_one_time;
				}
				else break;
			}
		}
	}
	//有完整文件,返回响应码"200 OK"
	else
	{
		sprintf(response,"%s 301 Moved Permanently\r\nLocation: https://10.0.0.1/index.html\r\nContent-Length: 0\r\n\r\n",httpVersion);
		write(client_sock,response,strlen(response));
		close(client_sock);
	}
	//关闭文件
	fclose(file);
	close(client_sock);
}

void handle_https_request(SSL*ssl)
{
	if (SSL_accept(ssl) == -1){
		perror("SSL_accept failed");
		return;
	}
    else {
		//读取用户请求报文
		char buf[BUFFER_SIZE] = {0};
        int bytes = SSL_read(ssl, buf, sizeof(buf));
		if (bytes <= 0) {
			int error_code = SSL_get_error(ssl, bytes);
			if (error_code == SSL_ERROR_SYSCALL || error_code == SSL_ERROR_SSL) {
				perror("SSL_read failed");
				// 根据实际情况，关闭连接
				int sock = SSL_get_fd(ssl);
				SSL_free(ssl);
				close(sock);
			}
			return ;
		}
		if (bytes < 0) {
			perror("SSL_read failed");
			return ;
		}
		buf[bytes]='\0';
		//解析http
		char method[16],url[256],httpVersion[16];
		int parsed=sscanf(buf,"%s %s %s",method,url,httpVersion);
		if (parsed != 3) {
			char *error_response = "HTTP/1.1 400 Bad Request\r\nContent-Length: 0\r\n\r\n";
			SSL_write(ssl, error_response, strlen(error_response));
			int sock = SSL_get_fd(ssl);
			SSL_free(ssl);
			close(sock);
			return;
		}
		//看是否有Range字段
		char *range=strstr(buf,"Range:");

		//处理最前面的'/'符号
		if(url[0]=='/')
		{
			int i=0;
			for(;url[i]!='\0' && url[i+1]!='\0';i++)
			{
				url[i]=url[i+1];
			}
			url[i]='\0';
		}

		//代开文件
		FILE *file=fopen(url,"rb");

		//获取文件大小
		struct stat st;
		stat(url,&st);
		size_t fileSize=st.st_size;

		char response[BUFFER_SIZE];

		//没有该文件,返回状态码 "404 Not Found"
		if(file==NULL)
		{
			sprintf(response,"HTTP/1.1 404 Not Found\r\nContent-Type: text/plain\r\nContent-Length: 13\r\n\r\n404 Not Found");
			SSL_write(ssl,response,strlen(response));
			int sock = SSL_get_fd(ssl);
			SSL_free(ssl);
			close(sock);
			return;
		}
		 //存在Range字段,返回状态码"206 Partial Content"
		else if(range)
		{
			long start,end;
			size_t rangeSize;
			//读取Range的范围start-end
			sscanf(range,"Range: bytes=%ld-%ld",&start,&end);
			//传送的内容大小
			if(!end) rangeSize=end-start+1;
			else rangeSize=fileSize-start;
			//发送响应报文
			sprintf(response,"HTTP/1.1 206 Partial Content\r\nContent-Type: appliccation/octer-stream\r\nContent-Length: %ld\r\n\r\n",rangeSize);

			SSL_write(ssl,response,strlen(response));
			//发送文件内容
			long contentLong;
			fseek(file,start,SEEK_SET); //设置光标
			char file_buffer[BUFFER_SIZE];
			size_t read_bytes_num; //读取的字节
			//end如果没有值(如:100-),则从start开始都发送,否则发送start-end范围的内容
			if(!end)
			{
				while((read_bytes_num=fread(file_buffer,1,sizeof(file_buffer),file))>0)
				{
					SSL_write(ssl,file_buffer,read_bytes_num);
				}
			}
			else
			{
				contentLong=end-start+1;
				while(contentLong>0)
				{
					//一次需要读取的字节
					size_t read_bytes_one_time=contentLong<BUFFER_SIZE?contentLong:BUFFER_SIZE;
					read_bytes_num=fread(file_buffer,1,read_bytes_one_time,file);
					if(read_bytes_one_time>0)
					{
						SSL_write(ssl,file_buffer,read_bytes_num);
						contentLong-=read_bytes_one_time;
					}
					else break;
				}
			}
		}
		//有完整文件,返回响应码"200 OK"
		else
		{
			//发送响应报文
			sprintf(response,"HTTP/1.1 200 OK\r\nContent-Type: appliccation/octet-stream\r\nContent-Length: %ld\r\n\r\n",fileSize);
			SSL_write(ssl,response,strlen(response));
			//发送文件
			char file_buffer[BUFFER_SIZE];
			size_t read_bytes_num; //读取的字节
			while((read_bytes_num=fread(file_buffer,1,sizeof(file_buffer),file))>0)
			{
				SSL_write(ssl,file_buffer,read_bytes_num);
			}
		}
        SSL_write(ssl, response, strlen(response));
		//关闭文件
		fclose(file);
    }
    int sock = SSL_get_fd(ssl);
    SSL_free(ssl);
    close(sock);

	return;
}

void *threadHttp(void*pvoid)
{
	//init socket listening to port 80
	int sock80=socket(AF_INET,SOCK_STREAM,0);
	if(sock80<0){
		perror("Opening socket failed");
		exit(1);
	}
	int enable80=1;
	if(setsockopt(sock80,SOL_SOCKET,SO_REUSEADDR,&enable80,sizeof(int))<0)
	{
		perror("setsockopt(SO_REUSEADDR) failed");
		exit(1);
	}
	struct sockaddr_in addr80;
	bzero(&addr80,sizeof(addr80));
	addr80.sin_family=AF_INET;
	addr80.sin_addr.s_addr=INADDR_ANY;
	addr80.sin_port=htons(80);
	if(bind(sock80,(struct sockaddr*)&addr80,sizeof(addr80))<0)
	{
		perror("Bind failed");
		exit(1);
	}
	listen(sock80,10);
	while(1)
	{
		int client_sock = accept(sock80, NULL, NULL);
		if (client_sock >= 0) {
			handle_http_request(client_sock);
		}
	}

}

void *threadHttps(void*pvoid)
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
	int sock443 = socket(AF_INET, SOCK_STREAM, 0);
	if (sock443 < 0) {
		perror("Opening socket failed");
		exit(1);
	}

	int enable443 = 1;
	if (setsockopt(sock443, SOL_SOCKET, SO_REUSEADDR, &enable443, sizeof(int)) < 0) {
		perror("setsockopt(SO_REUSEADDR) failed");
		exit(1);
	}

	struct sockaddr_in addr443;
	bzero(&addr443, sizeof(addr443)); 
	addr443.sin_family = AF_INET;
	addr443.sin_addr.s_addr = INADDR_ANY;
	addr443.sin_port = htons(443); 

	if (bind(sock443, (struct sockaddr*)&addr443, sizeof(addr443)) < 0) {
		perror("Bind failed");
		exit(1);
	}
	listen(sock443, 10);  

	//accept HTTP connections
    while (1) {

		//443端口接收https请求
		int client_https_sock = accept(sock443, NULL, NULL);
		SSL *ssl = SSL_new(ctx);
        if (client_https_sock >= 0) {
            SSL_set_fd(ssl, client_https_sock);
			//如果SSL/TLS握手失败
            if (SSL_accept(ssl) <= 0) {
                perror("SSL accept failed");
                SSL_free(ssl);
                close(client_https_sock);
                continue;
            }
			handle_https_request(ssl);
        }
    }
    SSL_CTX_free(ctx);
}

int main()
{
	pthread_t tid[2];
	int result;
	
	result = pthread_create(&tid[0], NULL, threadHttp, NULL);
	if (result != 0) {
		perror("Error creating HTTP thread");
		exit(1);
	}
	
	result = pthread_create(&tid[1], NULL, threadHttps, NULL);
	if (result != 0) {
		perror("Error creating HTTPS thread");
		exit(1);
	}
	while(1);
	return 0;
}


