package main

import (
	"bufio"
	"encoding/json"
	"fmt"
	"log"
	"net"
	"os"
	"os/signal"
	"sync/atomic"
	"syscall"
	"time"

	"github.com/fsnotify/fsnotify"
)

type Event struct {
	Type string `json:"type"`
	Data struct {
		Line  string `json:"line"`
		Level string `json:"level"`
		Ts    string `json:"ts"`
	} `json:"data"`
}
type Command struct {
	Cmd string `json:"cmd"`
}

const sockPath = "/tmp/livelogstreamer.sock"

var logChan = make(chan Event)

func main() {
	if len(os.Args) < 2 {
		fmt.Printf("Usage: ./x <filePath>")
		os.Exit(1)
	}
	filepath := os.Args[1]
	os.Remove(sockPath)
	ln, err := net.Listen("unix", sockPath)
	if err != nil {
		log.Fatal("list err: ", err)
	}
	defer os.Remove(sockPath)
	fmt.Printf("listening on: %s", sockPath)

	sig := make(chan os.Signal, 1)
	signal.Notify(sig, syscall.SIGINT, syscall.SIGTERM)
	go func() {
		<-sig
		ln.Close()
		os.Exit(0)
	}()

	go func() {
		for {
			conn, err := ln.Accept()
			if err != nil {
				log.Println("Accept error:", err)
				return
			}
			go handleConn(conn)
		}
	}()
	file, err := os.Open(filepath)
	if err != nil {
		fmt.Println("coulnd't open the file: ", err)
		os.Exit(1)
	}
	defer file.Close()
	stat, err := os.Stat(filepath)
	if err != nil {
		fmt.Printf("err stating file: %v\n", err)
		os.Exit(1)
	}
	file.Seek(stat.Size(), 0)
	fmt.Println("we opened file with name as: ", stat.Name())
	watcher, err := fsnotify.NewWatcher()
	if err != nil {
		log.Println("err creatin watcher: ", err)
		os.Exit(1)
	}
	defer watcher.Close()
	dir := filepath
	if info, err := os.Stat(filepath); err == nil && !info.IsDir() {
		dir = filepath[:len(filepath)-len(info.Name())]
		if dir == "" {
			dir = "."
		}
	}
	if err := watcher.Add(dir); err != nil {
		fmt.Printf("err watching directory: %v\n", err)
		os.Exit(1)
	}
	watcher.Add(filepath)
	scanner := bufio.NewScanner(file)
	currentSize := stat.Size()

	go func() {
		for {
			for scanner.Scan() {
				var ev Event
				line := scanner.Text()
				if err := json.Unmarshal([]byte(line), &ev); err != nil {
					log.Println("json unmarshal err: ", err)
				}
				event := Event{
					Type: "log",
					Data: struct {
						Line  string `json:"line"`
						Level string `json:"level"`
						Ts    string `json:"ts"`
					}{
						Line:  ev.Data.Line,
						Level: ev.Data.Level,
						Ts:    ev.Data.Ts,
					},
				}
				// fmt.Println("we send it: ", ev.Data.Line)
				logChan <- event
			}
			select {
			case event, ok := <-watcher.Events:
				if !ok {
					return
				}
				if event.Op&fsnotify.Write == fsnotify.Write || event.Name == filepath {
					newStat, err := file.Stat()
					if err != nil {
						continue
					}
					if newStat.Size() < currentSize {
						file.Seek(0, 0)
					}
					currentSize = newStat.Size()
					scanner = bufio.NewScanner(file)
				}
				if event.Op&fsnotify.Create == fsnotify.Create && event.Name == filepath {
					file.Close()
					file, _ = os.Open(filepath)
					scanner = bufio.NewScanner(file)
					currentSize = 0
				}
			case err, ok := <-watcher.Errors:
				if !ok {
					return
				}
				fmt.Fprintf(os.Stderr, "Watcher error: %v\n", err)
			}
		}
	}()
	select {}
}

var paused atomic.Bool

func handleConn(conn net.Conn) {
	defer conn.Close()
	fmt.Println("Qt connected!")
	sendEvent(conn, Event{Type: "log", Data: struct {
		Line  string `json:"line"`
		Level string `json:"level"`
		Ts    string `json:"ts"`
	}{
		Line:  "line",
		Level: "Level",
		Ts:    "Ts",
	},
	})
	// TODO: signal Qt
	go func() {
		dec := json.NewDecoder(conn)
		for {
			var cmd Command
			if err := dec.Decode(&cmd); err != nil {
				return
			}
			log.Printf("got command: %s", cmd.Cmd)
			switch cmd.Cmd {
			case "clear":
				paused.Store(true)
				sendEvent(conn, Event{Type: ""})
			}
		}
	}()
	ticker := time.NewTicker(1 * time.Second)
	defer ticker.Stop()
	for {
		select {
		case <-ticker.C:
			if paused.Load() {
				return
			}

		case event := <-logChan:
			fmt.Println("Log read  - ", event.Data.Line)
			if err := sendEvent(conn, event); err != nil {
				fmt.Println("i guess client left...")
				return
			}
			fmt.Println("Event sent! ")
		}

	}
}
func sendEvent(conn net.Conn, event Event) error {
	data, err := json.Marshal(event)
	if err != nil {
		return err
	}
	data = append(data, '\n')
	_, err = conn.Write(data)
	return err
}
