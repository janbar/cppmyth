#if (defined(_WIN32) || defined(_WIN64))
#define __WINDOWS__
#endif

#ifdef __WINDOWS__
#include <WinSock2.h>
#include <Windows.h>
#include <time.h>
#define usleep(t) Sleep((DWORD)(t)/1000)
#define sleep(t)  Sleep((DWORD)(t)*1000)
#else
#include <unistd.h>
#include <sys/time.h>
#include <signal.h>
#endif

#include <mythdebug.h>
#include <mythtypes.h>
#include <mythcontrol.h>
#include <mytheventhandler.h>
#include <mythfileplayback.h>
#include <mythlivetvplayback.h>
#include <mythrecordingplayback.h>
#include <mythwsapi.h>

#include <cstdio>
#include <cstring>

void mySigHandler(int sig)
{
  fprintf(stderr, "INFO: signal %d ignored\n", sig);
}

void usage(const char * cmd)
{
  fprintf(stderr,"Usage: %s\n"
          "  --host=<IP>              The backend IP\n"
          "  --proto=<6543>           The protocol port     (6543)\n"
          "  --wsapi=<6544>           The service API port  (6544)\n"
          "  --ssl                    Enable SSL for API    (Required for port 6554)\n"
          "  --pin=<0000>             The security PIN      ('0000')\n"
          "  --username=<admin>       The user name         ('admin')\n"
          "  --password=<mythtv>      The user password     ('myhtv')"
          "\n", cmd);
  exit(EXIT_SUCCESS);
}

int main(int argc, char** argv)
{
  int ret = 0;
#ifdef __WINDOWS__
  //Initialize Winsock
  WSADATA wsaData;
  if ((ret = WSAStartup(MAKEWORD(2, 2), &wsaData)))
    return ret;
#else
  (void)signal(SIGPIPE, mySigHandler);
#endif /* __WINDOWS__ */

  struct
  {
    std::string   host;
    unsigned      proto_port;
    unsigned      wsapi_port;
    std::string   pin;
    std::string   user_name;
    std::string   password;
    bool          ssl;
  } config;

  config.host = "127.0.0.1";
  config.proto_port = 6543;
  config.wsapi_port = 6544;
  config.pin = "0000";
  config.user_name = "admin";
  config.password = "mythtv";
  config.ssl = false;

  if (argc > 1)
  {
    for (int i = 1; i < argc; ++i)
    {
      if (strncmp("--host=", argv[i], 7) == 0)
        config.host.assign(argv[i]+7);
      else if (strncmp("--proto=", argv[i], 8) == 0)
        config.proto_port = atoi(argv[i]+8);
      else if (strncmp("--wsapi=", argv[i], 8) == 0)
        config.wsapi_port = atoi(argv[i]+8);
      else if (strncmp("--pin=", argv[i], 6) == 0)
        config.pin.assign(argv[i]+6);
      else if (strncmp("--username=", argv[i], 11) == 0)
        config.user_name.assign(argv[i]+11);
      else if (strncmp("--password=", argv[i], 11) == 0)
        config.password.assign(argv[i]+11);
      else if (strncmp("--ssl", argv[i], 6) == 0)
        config.ssl = true;
      else if (strncmp("--help", argv[i], 7) == 0)
        usage(argv[0]);
      else if (strncmp("-h", argv[i], 3) == 0)
        usage(argv[0]);
      else
      {
        fprintf(stderr,"Invalid argument (%s)\n", argv[i]);
        return EXIT_FAILURE;
      }
    }
  }
  else
  {
    usage(argv[0]);
  }

  Myth::ChannelPtr chantest;

  {
    Myth::DBGLevel(MYTH_DBG_WARN);
    Myth::Control control(config.host, config.proto_port, config.wsapi_port, config.pin);
    control.WithAuthorization(config.user_name, config.password)
           .WithSSL(config.ssl);

    fprintf(stderr, "\n***\n*** Testing web service GetSetting\n***\n");
    Myth::SettingPtr set = control.GetSetting("LiveTVPriority", true);
    if (set)
      fprintf(stderr,"setting: [%s] = %s\n", set->key.c_str(), set->value.c_str());

    fprintf(stderr, "\n***\n*** Testing web service GetSettings\n***\n");
    Myth::SettingMapPtr sets = control.GetSettings(true);
    for (Myth::SettingMap::iterator it = sets->begin(); it != sets->end(); ++it)
      fprintf(stderr,"setting: [%s] = %s\n", it->second->key.c_str(), it->second->value.c_str());

    fprintf(stderr, "\n***\n*** Testing web service GetRecordedList\n***\n");
    Myth::ProgramListPtr pl = control.GetRecordedList();
    for (Myth::ProgramList::const_iterator it = pl->begin(); it != pl->end(); ++it)
    {
      fprintf(stderr, "%s | %ld | %s | %s |", (*it)->fileName.c_str(), (long)(*it)->fileSize, (*it)->category.c_str(), (*it)->title.c_str());
      fprintf(stderr, " %s | %u\n", (*it)->recording.storageGroup.c_str(), (*it)->channel.chanId);
      for (std::vector<Myth::Artwork>::const_iterator ita = (*it)->artwork.begin(); ita != (*it)->artwork.end(); ++ita)
        fprintf(stderr, ">>>> Artwork: %s | %s\n", ita->fileName.c_str(), ita->type.c_str());
    }

    if (!pl->empty())
    {
      fprintf(stderr, "\n***\n*** Testing web service GetRecorded\n***\n");

      Myth::ProgramPtr prog = control.GetRecorded((*pl)[0]->channel.chanId, (*pl)[0]->recording.startTs);
      if (prog)
        fprintf(stderr, "%s | %lu | %s\n", prog->fileName.c_str(), prog->recording.startTs, prog->title.c_str());
      else
      {
        fprintf(stderr,"ERROR: Fetching program data failed\n");
        return EXIT_FAILURE;
      }

      fprintf(stderr, "\n***\n*** Testing web service SetSavedBookmark\n***\n");

      int64_t svp = prog->fileSize / 3;
      fprintf(stderr,"Save bookmark at byte %lld returns %s\n", (long long)svp, (control.SetSavedBookmark(*prog, 1, svp) ? "true": "false"));

      fprintf(stderr, "\n***\n*** Testing web service GetSavedBookmark\n***\n");

      int64_t pos = control.GetSavedBookmark(*prog, 1);
      fprintf(stderr,"Get saved bookmark returns position %u\n", (unsigned)pos);
      int64_t ptm = control.GetSavedBookmark(*prog, 2);
      fprintf(stderr,"Get saved bookmark returns time %u ms\n", (unsigned)ptm);
    }

    fprintf(stderr, "\n***\n*** Testing web service GetCaptureCard\n***\n");

    Myth::CaptureCardListPtr card = control.GetCaptureCardList();
    for (Myth::CaptureCardList::const_iterator it2 = card->begin(); it2 != card->end(); ++it2)
      fprintf(stderr, "Card: %u | %s\n", (*it2)->cardId, (*it2)->cardType.c_str());

    fprintf(stderr, "\n***\n*** Testing web service GetVideoSource\n***\n");

    Myth::VideoSourceListPtr source = control.GetVideoSourceList();
    for (Myth::VideoSourceList::const_iterator it3 = source->begin(); it3 != source->end(); ++it3)
      fprintf(stderr, "Source: %u | %s\n", (*it3)->sourceId, (*it3)->sourceName.c_str());

    fprintf(stderr, "\n***\n*** Testing web service GetChannelList\n***\n");

    if (!source->empty())
    {
      Myth::ChannelListPtr channel = control.GetChannelList((*source)[0]->sourceId);
      for (Myth::ChannelList::const_iterator it4 = channel->begin(); it4 != channel->end(); ++it4)
        fprintf(stderr, "Channel: %u | %u | %s | %s | %s\n", (*it4)->sourceId, (*it4)->chanId,
                (*it4)->channelName.c_str(), (*it4)->chanNum.c_str(), (*it4)->iconURL.c_str());
      time_t now = time(NULL);

      fprintf(stderr, "\n***\n*** Testing web service GetProgramGuide\n***\n");
      for (unsigned ci = 0; ci < channel->size(); ++ci)
      {
        Myth::ProgramMapPtr epg = control.GetProgramGuide((*channel)[ci]->chanId, now, now+(24*3600));
        for (Myth::ProgramMap::const_iterator it5 = epg->begin(); it5 != epg->end(); ++it5)
        {
          fprintf(stderr, "Guide ChanId: %u : %lu ", (*channel)[ci]->chanId, it5->first);
          fprintf(stderr, "%lu | ", it5->second->endTime);
          fprintf(stderr, "%s | %s\n", it5->second->category.c_str(), it5->second->title.c_str());
        }
      }

      fprintf(stderr, "\n***\n*** Channel(WSAPI) / CardList(WSAPI) / CardInput(proto) \n***\n");

      if (!channel->empty())
      {
        chantest = (*channel)[0];

        Myth::CaptureCardListPtr clist = control.GetCaptureCardList();
        Myth::DBGLevel(MYTH_DBG_PROTO);
        for (unsigned i = 0; i < clist->size(); ++i)
        {
          Myth::ProtoRecorder recorder((*clist)[i]->cardId, config.host, config.proto_port);
          recorder.IsTunable(*chantest);
        }
        Myth::DBGLevel(MYTH_DBG_WARN);
      }
    }

    fprintf(stderr, "\n***\n*** Testing protocol command: starting event handler\n***\n");
    Myth::EventHandler event(config.host, config.proto_port);
    if (!event.Start())
    {
      fprintf(stderr,"ERROR: Starting event handler failed\n");
      return EXIT_FAILURE;
    }

    sleep(1);
    if (!event.IsRunning() || !event.IsConnected())
    {
      fprintf(stderr,"ERROR: Event handler not connected\n");
      return EXIT_FAILURE;
    }

    Myth::DBGLevel(MYTH_DBG_PROTO);

    if (!pl->empty())
    {
      fprintf(stderr, "\n***\n*** Testing protocol transfer\n***\n");
      int n = pl->size() >> 1;

      Myth::RecordingPlayback pb(event);
      //Myth::RecordingPlayback pb(config.host, config.proto_port);
      //Myth::FilePlayback pb(config.host, config.proto_port);
      //pb.openTransfer(pl[n]->FileName, pl[n]->Recording.StorageGroup);
      if (!pb.OpenTransfer((*pl)[n]))
        return EXIT_FAILURE;
      char buf[64000];
      int l = 0, i = 0;
      for (; i < 30; ++i)
      {
        l = pb.Read(buf, 64000);
        if (l < 0)
          break;
        if (l == 0)
          usleep(100000);
      }
      if (l < 0)
        fprintf(stderr,"ERROR: File transfer failed at loop %d\n", i);
      pb.CloseTransfer();

      fprintf(stderr, "\n***\n*** Testing protocol command queryGenpixmap\n***\n");
      control.QueryGenPixmap(*(*pl)[n]);
    }

    Myth::DBGLevel(MYTH_DBG_PROTO);

    if (chantest)
    {
      fprintf(stderr, "\n***\n*** Testing protocol LiveTV for 1 min :channum %s Stream is TMP.mpg\n***\n", chantest->chanNum.c_str());

      Myth::LiveTVPlayback lp(event);
      if (lp.SpawnLiveTV(chantest))
      {
        FILE* file = fopen("TMP.mpg", "wb");
        char buf[64000];
        int r = 0;
        for (int i = 0; i < 200; ++i)
        {
          if ((r = lp.Read(buf, 64000)) == 0)
            usleep(100000);
          else if (r < 0)
            break;
          r = fwrite(buf, 1, r, file);
          if (i == 50)
            lp.KeepLiveRecording(true);
          if (i == 150)
            lp.KeepLiveRecording(false);
        }
        fclose(file);
        lp.StopLiveTV();
      }
    }
    event.Stop();

    Myth::DBGLevel(MYTH_DBG_ERROR);

    fprintf(stderr, "\n***\n*** Testing web services RecordSchedule\n***\n");
    unsigned proto = control.CheckService();
    Myth::RecordScheduleListPtr rl = control.GetRecordScheduleList();
    for (unsigned i = 0; i < rl->size(); ++i)
    {
      fprintf(stderr,"List existing record: rec %u | %s | %s | %d | %d | %d | %d\n",
              (*rl)[i]->recordId, (*rl)[i]->type.c_str(), (*rl)[i]->title.c_str(),
              Myth::RuleTypeFromString(proto, (*rl)[i]->type),
              Myth::DupInFromString(proto, (*rl)[i]->dupIn),
              Myth::DupMethodFromString(proto, (*rl)[i]->dupMethod),
              Myth::SearchTypeFromString(proto, (*rl)[i]->searchType));
    }

    if (false && chantest)
    {
      Myth::RecordSchedule rec = Myth::RecordSchedule();
      rec.chanId = chantest->chanId;
      rec.callSign = chantest->callSign;
      rec.title = "Testing LIB";
      rec.startTime = time(NULL) + 3600;
      rec.endTime = rec.startTime + 3600;
      rec.type_t = Myth::RT_SingleRecord;
      rec.searchType_t = Myth::ST_NoSearch;
      rec.dupMethod_t = Myth::DM_CheckNone;
      rec.dupIn_t = Myth::DI_InAll;
      rec.findDay = 0;
      rec.findTime = "00:00:00";

      Myth::DBGLevel(MYTH_DBG_DEBUG);
      if (!control.AddRecordSchedule(rec))
      {
        fprintf(stderr,"ERROR: Add record schedule failed\n");
        return EXIT_FAILURE;
      }

      Myth::RecordSchedulePtr rc = control.GetRecordSchedule(rec.recordId);
      if (rc)
      {
        fprintf(stderr,"New record: rec %u | %s \n", rc->recordId, rc->title.c_str());
        Myth::DBGLevel(MYTH_DBG_DEBUG);
        fprintf(stderr,"Removing record %u returns %d\n", rc->recordId, control.RemoveRecordSchedule(rc->recordId));
        Myth::DBGLevel(MYTH_DBG_WARN);
      }
      else
      {
        fprintf(stderr,"ERROR: Fetching record schedule %d failed\n", rc->recordId);
        return EXIT_FAILURE;
      }
    }

    {
      Myth::ProgramListPtr ll = control.GetUpcomingList();
      for (unsigned i = 0; i < ll->size(); ++i)
      {
        fprintf(stderr,"List up comming: %s | rec %u | type %u\n", (*ll)[i]->title.c_str(), (*ll)[i]->recording.recordId, (*ll)[i]->recording.recType);
      }
    }
    {
      Myth::ProgramListPtr ll = control.GetConflictList();
      for (unsigned i = 0; i < ll->size(); ++i)
      {
        fprintf(stderr,"List conflict: %s |rec %u | type %u\n", (*ll)[i]->title.c_str(), (*ll)[i]->recording.recordId, (*ll)[i]->recording.recType);
      }
    }

    {
      Myth::ProgramListPtr ll = control.GetExpiringList();
      for (unsigned i = 0; i < ll->size(); ++i)
      {
        fprintf(stderr,"List expiring: %s | rec %u | type %u\n", (*ll)[i]->title.c_str(), (*ll)[i]->recording.recordId, (*ll)[i]->recording.recType);
      }
    }
  }

  //out:
#ifdef __WINDOWS__
  WSACleanup();
#endif /* __WINDOWS__ */
  return ret;
}
